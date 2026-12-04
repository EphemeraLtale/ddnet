// Build on Windows with MinGW-w64:
// gcc -std=c11 -O2 -Wall -Wextra -municode -mwindows -s -o Play-Offline.exe launcher.c -lole32 -luser32
#define WIN32_LEAN_AND_MEAN
#define _WIN32_WINNT 0x0602
#include <windows.h>
#include <objbase.h>
#include <strsafe.h>
#include <wchar.h>

static BOOL launch(const wchar_t *exe, wchar_t *args, DWORD flags, PROCESS_INFORMATION *process)
{
	STARTUPINFOW startup = {0};
	startup.cb = sizeof(startup);
	return CreateProcessW(exe, args, NULL, NULL, FALSE, flags, NULL, NULL, &startup, process);
}

// DDNet writes through a temporary file and renames it after successfully binding its UDP socket.
static unsigned read_port(const wchar_t *path)
{
	HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL);
	if(file == INVALID_HANDLE_VALUE)
		return 0;
	char bytes[8];
	DWORD size = 0;
	BOOL ok = ReadFile(file, bytes, sizeof(bytes), &size, NULL);
	CloseHandle(file);
	if(!ok || size != 4)
		return 0;
	unsigned port = 0;
	for(DWORD i = 0; i < size; ++i)
	{
		if(bytes[i] < '0' || bytes[i] > '9')
			return 0;
		port = port * 10 + (unsigned)(bytes[i] - '0');
	}
	return port >= 8303 && port <= 8310 ? port : 0;
}

static HANDLE request_shutdown(const wchar_t *pipe_name)
{
	HANDLE pipe = CreateFileW(pipe_name, GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);
	if(pipe != INVALID_HANDLE_VALUE)
	{
		static const char command[] = "shutdown\n";
		DWORD written;
		WriteFile(pipe, command, sizeof(command) - 1, &written, NULL);
	}
	return pipe;
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE previous, PWSTR cmdline, int show)
{
	(void)instance; (void)previous; (void)cmdline; (void)show;
	const wchar_t *error = NULL;
	DWORD exit_code = 1;
	PROCESS_INFORMATION server = {0}, client = {0};
	HANDLE job = NULL, lock = INVALID_HANDLE_VALUE;
	wchar_t exe_path[32768], port_path[128] = L"", pipe_path[128] = L"";
	DWORD path_length = GetModuleFileNameW(NULL, exe_path, ARRAYSIZE(exe_path));
	wchar_t *last_slash = path_length && path_length < ARRAYSIZE(exe_path) ? wcsrchr(exe_path, L'\\') : NULL;
	if(!last_slash)
	{
		error = L"无法定位游戏文件夹。";
		goto finish;
	}
	*last_slash = L'\0';
	if(!SetCurrentDirectoryW(exe_path) || GetFileAttributesW(L"data\\maps\\Tutorial.map") == INVALID_FILE_ATTRIBUTES ||
		GetFileAttributesW(L"storage.cfg") == INVALID_FILE_ATTRIBUTES)
	{
		error = L"请先完整解压 ZIP，再从解压后的文件夹打开 Play-Offline.exe。";
		goto finish;
	}
	if(!CreateDirectoryW(L"offline-data", NULL) && GetLastError() != ERROR_ALREADY_EXISTS)
	{
		error = L"无法建立存档目录。请把游戏解压到你的可写文件夹。";
		goto finish;
	}
	lock = CreateFileW(L"offline-data\\session.lock", GENERIC_READ | GENERIC_WRITE | DELETE, 0, NULL,
		OPEN_ALWAYS, FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, NULL);
	if(lock == INVALID_HANDLE_VALUE)
	{
		error = GetLastError() == ERROR_SHARING_VIOLATION ? L"这个文件夹中的单机版已经在运行。" : L"无法写入 offline-data 存档目录。";
		goto finish;
	}

	// Keep Windows file associations and optional web requests local to this session.
	if(!SetEnvironmentVariableW(L"DDNET_SKIP_SHELL_REGISTER", L"1") ||
		!SetEnvironmentVariableW(L"HTTPS_PROXY", L"http://127.0.0.1:1") ||
		!SetEnvironmentVariableW(L"HTTP_PROXY", L"http://127.0.0.1:1") ||
		!SetEnvironmentVariableW(L"ALL_PROXY", L"http://127.0.0.1:1") ||
		!SetEnvironmentVariableW(L"NO_PROXY", L"127.0.0.1,localhost,::1"))
	{
		error = L"无法初始化离线会话。";
		goto finish;
	}

	// A job owns only this launcher's server. Closing the launcher also releases it after a crash.
	job = CreateJobObjectW(NULL, NULL);
	JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits = {0};
	limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
	if(!job || !SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limits, sizeof(limits)))
	{
		error = L"无法初始化本地服务器。";
		goto finish;
	}
	GUID id;
	wchar_t guid[40];
	if(FAILED(CoCreateGuid(&id)) || !StringFromGUID2(&id, guid, ARRAYSIZE(guid)))
	{
		error = L"无法建立独立的单机会话。";
		goto finish;
	}
	StringCchPrintfW(port_path, ARRAYSIZE(port_path), L"offline-data\\port-%ls.txt", guid);
	StringCchPrintfW(pipe_path, ARRAYSIZE(pipe_path), L"\\\\.\\pipe\\DDNet-offline-%ls", guid);
	wchar_t server_args[1024];
	StringCchPrintfW(server_args, ARRAYSIZE(server_args),
		L"DDNet-Server.exe --silent \"bindaddr 127.0.0.1\" \"sv_ipv4only 1\" \"sv_register 0\" "
		L"\"sv_port 0\" \"sv_port_file port-%ls.txt\" \"sv_input_fifo DDNet-offline-%ls\" "
		L"\"sv_map Tutorial\" \"logfile offline-server.log\"", guid, guid);
	if(!launch(L".\\DDNet-Server.exe", server_args, CREATE_SUSPENDED | CREATE_NO_WINDOW, &server))
	{
		error = L"无法启动 DDNet-Server.exe。请确认压缩包已完整解压。";
		goto finish;
	}
	if(!AssignProcessToJobObject(job, server.hProcess) || ResumeThread(server.hThread) == (DWORD)-1)
	{
		TerminateProcess(server.hProcess, 1);
		error = L"无法启动受管理的本地服务器。";
		goto finish;
	}
	ULONGLONG deadline = GetTickCount64() + 45000;
	unsigned port = 0;
	while(GetTickCount64() < deadline && WaitForSingleObject(server.hProcess, 100) == WAIT_TIMEOUT)
	{
		port = read_port(port_path);
		if(port)
			break;
	}
	if(!port)
	{
		error = L"本地服务器未能就绪。请查看 offline-data\\offline-server.log；端口 8303 至 8310 中至少需要一个可用端口。";
		goto finish;
	}

	wchar_t client_args[768];
	const wchar_t *initial_language = GetFileAttributesW(L"offline-data\\settings_ddnet.cfg") == INVALID_FILE_ATTRIBUTES ?
		L"\"cl_languagefile languages/simplified_chinese.txt\" " : L"";
	StringCchPrintfW(client_args, ARRAYSIZE(client_args),
		L"DDNet.exe --silent %ls\"cl_show_welcome 0\" \"cl_download_skins 0\" \"br_indicate_finished 0\" "
		L"\"logfile offline-client.log\" \"connect 127.0.0.1:%u\"", initial_language, port);
	if(!launch(L".\\DDNet.exe", client_args, CREATE_NO_WINDOW, &client))
	{
		error = L"无法启动 DDNet.exe。请确认压缩包中的游戏和 DLL 文件都已解压。";
		goto finish;
	}
	WaitForSingleObject(client.hProcess, INFINITE);
	GetExitCodeProcess(client.hProcess, &exit_code);
	if(exit_code != 0)
		error = L"客户端已退出，详情请查看 offline-data\\offline-client.log。";

finish:
	if(client.hThread) CloseHandle(client.hThread);
	if(client.hProcess) CloseHandle(client.hProcess);
	if(server.hThread) CloseHandle(server.hThread);
	if(server.hProcess && WaitForSingleObject(server.hProcess, 0) == WAIT_TIMEOUT)
	{
		// Keep the client end connected until the server polls its control pipe.
		HANDLE pipe = request_shutdown(pipe_path);
		WaitForSingleObject(server.hProcess, 4000);
		if(pipe != INVALID_HANDLE_VALUE) CloseHandle(pipe);
	}
	if(job) CloseHandle(job);
	if(server.hProcess) CloseHandle(server.hProcess);
	if(port_path[0]) DeleteFileW(port_path);
	if(lock != INVALID_HANDLE_VALUE) CloseHandle(lock);
	if(error) MessageBoxW(NULL, error, L"DDNet 单机版", MB_OK | MB_ICONERROR);
	return (int)exit_code;
}
