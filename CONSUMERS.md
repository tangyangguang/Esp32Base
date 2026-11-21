# 使用项目

下表来自各仓实际构建配置和调用点的只读核对。应用升级与设备验收以各责任仓为准。

| 消费方 | 当前接入 | 升级时核对 |
| --- | --- | --- |
| [Esp32_Fan_4P](../../devices/Esp32_Fan_4P/platformio.ini) | 工作区 symlink，主固件为 `LOCAL`，使用认证 Web、Web OTA 和 WiFi 省电 | 原生测试与 ESP32/Core 2 目标构建已通过。后续实机核对风扇控制、参数保存和本地 Web。 |
| [Esp32_Faucet](../../devices/Esp32_Faucet/platformio.ini) | 工作区 symlink，主固件为 `LOCAL`，启用 Web 文件维护，应用维护 V5 分段环形记录 | 核对格式化成功后记录存储恢复，以及固件升级后既有记录可读。 |
| [Esp32_Irrigation](../../devices/Esp32_Irrigation/firmware/platformio.ini) | 工作区 symlink，主固件为 `IOT` 并启用 Web 文件维护，独立记录测试为 `OFFLINE` | 核对局域网业务、MQTT/TLS、未确认记录保护、Store 重载和应用回调。 |
| [farm-auto-modbus Controller](../../devices/farm-auto-modbus/firmware/controller-esp32/platformio.ini) | 工作区 symlink，产品构建为 `LOCAL` 并启用 Web 文件维护，Controller 注册格式化成功回调 | 核对格式化回调和持久化子系统恢复；平台接入目标按项目规则核对 Profile。 |
| [iot-device SDK](../../platform/iot-device/sdk/src/ports/Esp32RecordStorage.h) | 平台记录端口接入受保护的 `RecordStore` | 升级时从 `StoreStatus.payloadSizeBytes` 读取载荷长度，并回归恢复、消费及释放检查点。 |

构建能力配置见 [Profile](docs/02_profiles.md)，Web 文件维护开关见 [接入与升级](docs/13_integration_and_upgrade.md#web-文件维护)，存储调用契约见 [RecordStore API](docs/03_api.md#35-esp32baserecordstore)。
