# ============================================================
#  CMakeLists.txt —— 在电脑上模拟编译/调试 STM8 项目的构建脚本
#  作用：把 STM8 的 C 代码用电脑的 gcc 编译成 Windows 程序，
#        让你可以在 VSCode 里打断点、单步、看变量。
#  注意：它【只】用于电脑模拟，不参与真机固件烧录（真机用 STVD）。
#
#  现在整个工程只有一个程序入口：src\lock_simple.c
#  生成 build\SmartLock.exe
# ============================================================

# 要求 cmake 版本不低于 3.16（版本太老不认后面的写法）
cmake_minimum_required(VERSION 3.16)

project(smart_mock C)

# 【必须】默认构建类型设为 Debug。
# 不设的话下面的 -g 调试信息根本不会加进去，gdb 能跑但看不到源码行、不能单步。
if(NOT CMAKE_BUILD_TYPE)
	set(CMAKE_BUILD_TYPE Debug CACHE STRING "" FORCE)
endif()

# 打开后 cmake 会自动生成 compile_commands.json，给 clangd（代码补全）读
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(CMAKE_C_STANDARD 99)

# -g  = 生成调试信息；-O0 = 关优化，代码和源码一一对应，打断点才准
set(CMAKE_C_FLAGS_DEBUG "-g -O0")

# 头文件搜索目录（等价于命令行 -I）
include_directories(${PROJECT_SOURCE_DIR}/inc
	${PROJECT_SOURCE_DIR}/STM8L15x_StdPeriph_Driver/inc
	C:/msys64/ucrt64/include
)

# 宏定义（等价于命令行 -D）
add_definitions(
	-D__CSMC__ # 告诉 stm8l15x.h：编译器是 Cosmic，别走 IAR 分支
	# -DSTM8L05X_HD_VL # 告诉 stm8l15x.h：芯片型号，过掉那行 #error
	-DMOCK_PC # 【模拟专用】标记"现在在电脑上跑"，源码据此换成假硬件
	"-D_asm(x)=" # 【模拟专用】把 Cosmic 的 _asm("sim") 变成空操作
)

add_executable(SmartLock
	main.c # ★ 唯一的业务文件，main() 也在这里
	mock_spl.c # 【模拟专用】STM8 标准库函数的假实现
	# ---------- 驱动层 ----------
	src/My_Usart.c
	src/My_Beep.c
	src/My_Motor.c
	src/My_Finger.c
	src/My_Other.c
	src/My_I2C_TCH.c
	src/password.c
	# 说明：src/stm8l15x_it.c 是 Cosmic 专用的中断文件（@far @interrupt 语法），
	# 电脑上编不过，所以不参与模拟构建。
)
