# ============================================================
#  CMakeLists.txt —— 在电脑上模拟编译/调试 STM8 项目的构建脚本
#  作用：把 STM8 的 C 代码用电脑的 gcc 编译成 Windows 程序，
#        让你可以在 VSCode 里打断点、单步、看变量。
#  注意：它【只】用于电脑模拟，不参与真机固件烧录。
# ============================================================

# 要求 cmake 版本不低于 3.16（版本太老不认后面的写法）
cmake_minimum_required(VERSION 3.16)

# 项目名 smart_mock，语言是 C
project(smart_mock C)

# 【必须】默认构建类型设为 Debug。
# 不设的话构建类型是空的，下面的 -g 调试信息根本不会加进去，
# 结果就是 gdb 能跑但看不到源码行、不能单步（提示 No symbol table info available）。
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Debug CACHE STRING "" FORCE)
endif()

# 【重点】打开后 cmake 会自动生成 compile_commands.json，
#        这个文件是给 clangd（代码分析与补全）读的
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# 使用 C99 标准（STM8 的库代码是 C99 风格）
set(CMAKE_C_STANDARD 99)

# -g  = 生成调试信息，没有它 gdb 无法显示行号、无法单步
# -O0 = 关闭优化，代码和源码一一对应，打断点才准确
set(CMAKE_C_FLAGS_DEBUG "-g -O0")

# 头文件搜索目录（等价于命令行的 -I）。
# ${PROJECT_SOURCE_DIR} 是 cmake 自带变量 = 项目根目录，写它就不用写死 D:/ 绝对路径
include_directories(
  ${PROJECT_SOURCE_DIR}/src
  ${PROJECT_SOURCE_DIR}/src/STM8L15x_StdPeriph_Driver/inc
)

# 宏定义（等价于命令行的 -D）
add_definitions(
  -D__CSMC__        # 告诉 stm8l15x.h：编译器是 Cosmic，别走 IAR 分支
  -DSTM8L05X_HD_VL  # 告诉 stm8l15x.h：芯片型号，过掉第 78 行的 #error
  -DMOCK_PC         # 【模拟专用】标记"现在是在电脑上跑"，源码里据此切换成假硬件
  "-D_asm(x)="      # 【模拟专用】把 Cosmic 的 _asm("sim") 变成空操作，电脑上不认识它
)

# 要生成的可执行文件名叫 mock_test（Windows 下最终是 build/mock_test.exe）
# 下面列出参与编译的所有 .c 文件
add_executable(mock_test
  main.c                      # 程序入口 int main(void)
  mock_spl.c                  # 【模拟专用】STM8 标准库函数的假实现
  src/My_Usart.c
  src/My_Beep.c
  src/My_Motor.c
  src/My_Finger.c
  src/My_Other.c
  src/My_I2C_TCH.c
  test.c
  # 注意：src/cv520.c 暂时没加入，因为它缺 cv520.h 头文件，PC 上编不过
)
