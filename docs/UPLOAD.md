# GitHub仓库与后续更新

本项目远程仓库为[Jij1ale/esp32](https://github.com/Jij1ale/esp32)，默认分支为`main`。整理后的源码在远程现有历史基础上提交，原电脑工程目录保持原样。

## 更新现有仓库

使用GitHub Desktop添加本地`esp32-hardware/`目录后，可检查改动、Commit，再Push origin。命令行方式如下：

```powershell
git status
git add .
git commit -m "Update project"
git push origin main
```

新电脑上可先克隆仓库：

```powershell
git clone https://github.com/Jij1ale/esp32.git
cd esp32
```

## 将源码副本上传到其他新仓库

在GitHub创建自己的空仓库后，为本地仓库配置对应远程地址再上传。ZIP源码包不含Git元数据；解压后的副本需先执行`git init -b main`。

仓库包含ESP-SR目标静态库与模型数据，请通过Git或GitHub Desktop提交整个源码目录。`.gitignore`仅忽略生成文件；语音模型和`.a`静态库属于保留依赖，需要提交。

交付目录旁的`preparation/`是本机检查记录，无需加入源码仓库。完整构建与设备连接说明见根目录README。
