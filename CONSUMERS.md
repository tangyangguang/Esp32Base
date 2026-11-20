# 使用项目

下表来自各仓实际构建配置和调用点的只读核对。应用升级与设备验收以各责任仓为准。

| 消费方 | 当前接入 | 升级时核对 |
| --- | --- | --- |
| [Esp32_Fan_4P](../../devices/Esp32_Fan_4P/platformio.ini) | 工作区 symlink，构建仍使用旧 `FULL` | 采用 `LOCAL`，显式声明实际使用的可选能力。检查风扇控制、参数保存和本地 Web。 |
| [Esp32_Faucet](../../devices/Esp32_Faucet/platformio.ini) | 工作区 symlink，构建仍使用旧 `FULL`，应用维护自己的循环记录文件 | 采用 `LOCAL`，评估以 `RecordStore` 替代循环文件实现。保留 Web 格式化及成功回调时显式启用 `ESP32BASE_ENABLE_WEB_FS=1`。 |
| [Esp32_Irrigation](../../devices/Esp32_Irrigation/firmware/platformio.ini) | 工作区 symlink，主固件为 `IOT`，独立记录测试为 `OFFLINE` | 保留局域网业务、MQTT/TLS 和未确认记录保护。保留 Web 格式化时显式启用 `ESP32BASE_ENABLE_WEB_FS=1`，核对 Store 重载和应用回调。 |
| [farm-auto-modbus Controller](../../devices/farm-auto-modbus/firmware/controller-esp32/platformio.ini) | 工作区 symlink，当前构建含 `LOCAL`，Controller 注册 Web 格式化成功回调 | 继续使用 Web 格式化时显式启用 `ESP32BASE_ENABLE_WEB_FS=1`，检查回调和持久化子系统恢复。平台接入阶段的 Profile 按项目规则执行。 |
| [iot-device SDK](../../platform/iot-device/sdk/src/ports/Esp32RecordStorage.h) | 平台记录端口接入受保护的 `RecordStore` | 升级时从 `StoreStatus.payloadSizeBytes` 读取载荷长度，并回归恢复、消费及释放检查点。 |

构建能力配置见 [Profile](docs/02_profiles.md)，Web 文件维护开关见 [接入与升级](docs/13_integration_and_upgrade.md#web-文件维护)，存储调用契约见 [RecordStore API](docs/03_api.md#35-esp32baserecordstore)。
