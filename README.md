# Backrooms — 第一人称低恐场景(OpenGL)

计算机图形图像处理上机作业:用 C++ + OpenGL + GLAD + GLFW + GLM 程序化生成一个第一人称视角的后室(Backrooms)低恐场景。
场景几何、材质纹理全部由代码在运行时生成,不依赖任何外部图片、模型、贴图或音频文件。

## 环境

- Windows 10/11 x64
- Visual Studio 2022(MSVC v143,已含 CMake 3.31)
- 依赖已随仓库提供,无需另外下载:
  - GLFW 3.4(`third_party/glfw-src`,以源码子工程编译)
  - GLAD(`third_party/glad`,OpenGL 3.3 core,已生成 loader)
  - GLM 0.9.8.5(`third_party/glm`,仅头文件)

## 构建

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
```

生成 `build/Release/backrooms.exe`。

## 运行

### 最简单的方式(双击)

| 文件 | 作用 |
|---|---|
| `build.bat` | 一键配置 + 编译(Release / x64) |
| `运行.bat` | 双击启动程序 |

第一次用先双击 `build.bat`,之后直接双击 `运行.bat` 即可。

### 命令行

从 exe 所在目录启动:

```powershell
cd build\Release
.\backrooms.exe
```

程序会先在当前目录找 `shaders/`,找不到再按 exe 所在目录找,因此在 Visual Studio 里按 F5 也能正常运行。

### Visual Studio

双击打开 `build\Backrooms.sln`,配置选 **Release**、平台选 **x64**,右键 `backrooms` 设为启动项目,再按 F5。

### 命令行参数

| 参数 | 说明 |
|---|---|
| `--seed <n>` | 固定随机种子,布局可复现(不填则每次不同) |
| `--pos <x,z>` | 指定出生坐标 |
| `--yaw <deg>` / `--pitch <deg>` | 指定初始朝向 |
| `--map` | 不打开窗口,在控制台打印文本版地图与统计 |
| `--selftest` | 无头自检:图连通性、穿墙、掉出地面、天花板净空 |
| `--shot <file.bmp>` | 离屏渲染一帧存为 BMP(用于生成文档截图) |

自检示例:

```powershell
.\backrooms.exe --seed 12345 --selftest
```

## 操作

| 按键 | 功能 |
|---|---|
| `W` `A` `S` `D` | 前后左右移动 |
| 鼠标 | 转向 |
| `Esc` | 退出 |

## 目录结构

```
CMakeLists.txt      构建脚本
src/                源码(C++ 与本地头文件)
shaders/            顶点/片元着色器(.vert / .frag),运行时从磁盘读取
third_party/        随仓库提供的依赖
docs/               项目说明文档与场景截图
scripts/            文档生成脚本
```

## 文档

- 项目说明(Word,提交用):[docs/项目说明.docx](docs/项目说明.docx)
- 项目说明(Markdown 源):[docs/项目说明.md](docs/项目说明.md)
- 场景截图(7 张):[docs/shots/](docs/shots/)
