DDNet 单机版 · Windows 64 位
这是 EphemeraLtale 基于开源游戏 DDNet 制作的社区版本，包含录像片段循环功能。

把整个 ZIP 解压到可写文件夹，双击 Play-Offline.exe，游戏会自动进入本机的 Tutorial 教学地图。这张图可以一个人完成。第一次启动默认使用简体中文。

游玩
  A、D 左右移动，空格跳跃，鼠标移动瞄准，鼠标右键发射钩索。跟随教学地图的提示练习。Esc 可以打开游戏菜单。退出游戏后，本次启动的本地服务器会自动关闭。

循环看一段录像
  默认开启自动录像。玩完一段后，按 Esc 并选择「断开连接」，返回主菜单后打开「回放」。在 auto 目录里选中刚才的录像并播放。按 Esc 显示播放工具栏，用两个剪辑标记依次设定起点和终点，再点旁边的循环箭头。可以调低播放速度反复看同一个动作，再点一次箭头恢复普通播放。

存档
  设置、录像和本地记录保存在游戏旁的 offline-data 文件夹。备份或更换版本时，一起复制这个文件夹。离线成绩保存在本机。

启动排查
  请完整解压所有文件。若无法进图，查看 offline-data 下的 offline-server.log 和 offline-client.log。本地服务器只监听 127.0.0.1，自动选择 8303 到 8310 之间的空闲端口。

项目：https://github.com/EphemeraLtale/ddnet
原作：https://ddnet.org/
教学地图：Tutorial，作者 unique2 和 Alisa。各项授权见随包附带的许可证与 data/maps/license.txt。
