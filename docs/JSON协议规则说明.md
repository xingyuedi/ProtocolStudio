# JSON 协议规则说明

`JsonConfigEngine` 从 JSON 对象构造协议解析器。`JsonProtocolAdapter` 把它包装成 `IProtocolPlugin`，由 PluginManager 扫描 `plugins/json_protocols/*.json` 自动注册。**不需要编译。**

## 1. 顶层字段

```json
{
  "id": "json_sensor",
  "name": "Sensor Frame",
  "version": "1.0.0",
  "framing": { ... },
  "fields": [ ... ],
  "checksum": { ... }
}
```

| 字段 | 必填 | 说明 |
|---|---|---|
| `id` | 否 | 插件 ID；省略时使用 `json_<文件名>` |
| `name` | 否 | UI 显示名 |
| `version` | 否 | 默认 `1.0` |
| `framing` | 是 | 切帧规则 |
| `fields` | 否 | 字段提取规则数组 |
| `checksum` | 否 | 校验规则；省略等价于 `none` |

所有数组下标、长度和偏移单位都是**字节**。

## 2. 切帧 framing

### 2.1 delimiter（起止符）

```json
"framing": {
  "type": "delimiter",
  "start": "AA 55",
  "end": "0D 0A",
  "includeDelimiters": false
}
```

- `start` / `end`：十六进制字符串，支持 `AA55`、`AA 55`、`0xAA,0x55`、`AA-55`。
- 至少提供一个。
- `includeDelimiters`：默认 true。为 false 时，字段 offset 相对于去掉起止符后的帧（payload），编码时会先构建 payload，再拼接 start/end。
- 只提供 `end` 时，从缓冲区开头找到第一个 end。
- 提供 `start` 时，会丢弃 start 之前的垃圾字节；找不到 start 时保留末尾 `start.size()-1` 字节，等待下一个数据块。
- 超过 `maxFrame` 仍未找到结束符时，产生一条 `valid=false` 的消息并清空缓冲。

### 2.2 fixed（定长）

```json
"framing": { "type": "fixed", "size": 8 }
```

`size` 必须 > 0 且 ≤ `maxFrame`。缓冲区中每凑满 `size` 字节产生一帧。

### 2.3 lengthField（长度字段）

```json
"framing": {
  "type": "lengthField",
  "offset": 1,
  "size": 2,
  "endian": "big",
  "includesHeader": false,
  "adjust": 0,
  "maxFrame": 4096
}
```

- `offset`：长度字段相对帧头的偏移。
- `size`：1..8 字节。
- `endian`：`big`（默认）或 `little`。
- `includesHeader`：长度值是否包含从帧头到长度字段本身的全部字节。
- `adjust`：在计算结果上加的修正值，可为负数（补偿尾部 CRC 等）。
- 帧长公式：
  - `includesHeader = true`：`frameSize = length + adjust`
  - `includesHeader = false`：`frameSize = offset + size + length + adjust`
- 非法长度（≤0、超过 maxFrame、短于头部）会产生 `valid=false` 消息并清空缓冲区以避免死锁。

### 2.4 maxFrame

`framing.maxFrame` 可选，默认 1048576，最大 67108864。所有切帧模式共享该上限。

## 3. 字段 fields

```json
"fields": [
  { "name": "deviceId", "label": "设备编号", "offset": 0, "size": 2, "type": "uint16", "endian": "big" },
  { "name": "temperature", "label": "温度", "offset": 2, "size": 2, "type": "int16",
    "endian": "big", "scale": 0.1, "unit": "C" },
  { "name": "status", "label": "状态", "offset": 4, "size": 1, "type": "uint8" },
  { "name": "text", "label": "文本", "offset": 5, "size": 8, "type": "string", "encoding": "utf-8" }
]
```

| 字段 | 必填 | 说明 |
|---|---|---|
| `name` | 是 | 写入 `parsed` 的键；同一协议内唯一 |
| `label` | 否 | 发送表单和界面显示用的中文标签；省略时使用 `name` |
| `offset` | 是 | 相对帧起点（或去掉分隔符后的起点） |
| `size` | 是 | 字节数 |
| `type` | 否 | 默认 `bytes` |
| `endian` | 否 | `big`（默认）/ `little`；对数值和浮点有效 |
| `scale` | 否 | 数值乘以该系数后写入 `parsed`；编码时除以该系数 |
| `unit` | 否 | 单位；显示在发送表单标签后，不写入 `parsed` |
| `encoding` | 否 | string 的编码，支持 `utf-8`（默认）、`latin1`、`ascii` |
| `bits` | 否 | 位域数组；仅适用于整数类型，详见下节 |

### 3.1 位域 bits

整数字段可以通过 `bits` 定义若干命名位域。位号 **0 表示字段值的最低位（LSB）**，与字段的 `endian` 无关：

```json
{
  "name": "flags",
  "label": "标志位",
  "offset": 5,
  "size": 2,
  "type": "uint16",
  "endian": "big",
  "bits": [
    { "name": "enabled", "label": "启用", "bitOffset": 0, "bitSize": 1 },
    { "name": "mode", "label": "模式", "bitOffset": 1, "bitSize": 3 },
    { "name": "alarm", "label": "告警", "bitOffset": 4, "bitSize": 1 }
  ]
}
```

| 位域字段 | 必填 | 说明 |
|---|---|---|
| `name` | 是 | 写入 `parsed` 的键；与普通字段、其他位域不能重名 |
| `label` | 否 | 发送表单显示的中文标签；省略时使用 `name` |
| `bitOffset` | 是 | 位偏移，0 为字段值 LSB |
| `bitSize` | 是 | 位宽，1..64；必须满足 `bitOffset + bitSize <= size * 8` |

规则：

- 父字段必须是整数类型（`int8`…`int64`、`uint8`…`uint64`），不能是 float/string/bytes/BCD；
- 带位域的父字段不能使用 `scale`；
- 同一位不能同时属于两个位域，重叠会在加载规则时报错；
- 解码时，父字段仍写入 `parsed`，同时写入每个位域：
  - `bitSize == 1`：`bool`；
  - `bitSize > 1`：无符号整数；
- 编码时，位域值会覆盖父字段中对应的位，其他位保持不变；也可以直接提供父字段值；
- 发送表单会自动把位域展开成独立输入项：1 位用复选框，多位用数值输入框。

示例：`flags = 0x0017` 解码为：

```text
flags   = 23
enabled = true   (bit 0)
mode    = 3      (bit 1..3)
alarm   = true   (bit 4)
```

支持的类型：

| type | 说明 |
|---|---|
| `uint8/uint16/uint32/uint64` | 无符号整数（size 建议 1/2/4/8） |
| `int8/int16/int32/int64` | 有符号整数，自动符号扩展 |
| `float32` | IEEE-754，size 必须 4 |
| `float64` | IEEE-754，size 必须 8 |
| `string` | 取到第一个 NUL 为止，按 encoding 解码 |
| `bytes` | 原样写入 `QByteArray` |
| `bcd` | 每字节两个十进制半字节；非法 BCD 标记 valid=false |
| `bool` | size 必须 1；0=false，非 0=true |

数值范围越界、字段超出帧长会标记 `valid=false`，并在 `error` 中说明。

## 4. 校验 checksum

```json
"checksum": {
  "type": "sum8",
  "offset": -1,
  "range": [0, -1],
  "field": "checksum"
}
```

| 字段 | 说明 |
|---|---|
| `type` | `none`（默认）、`sum8`、`crc16`（`crc16modbus` 为别名） |
| `algorithm` | crc16 目前只支持 `modbus` |
| `offset` | 校验值起始偏移；负数从帧尾倒数。sum8 默认 -1，crc16 默认 -2 |
| `range` | `[begin, end)`，支持负数从帧尾倒数。默认排除最后 1/2 字节 |
| `byteOrder` | 校验值的字节序，`little`（默认）/`big` |
| `field` | 可选；把读取到的校验值写入 `parsed[field]` |

- sum8：对 range 内所有字节求和，取低 8 位。
- crc16：Modbus 多项式 0xA001，初值 0xFFFF，结果按 `byteOrder` 比较。
- 校验失败仍返回消息，但 `valid=false`，`error` 包含 `checksum mismatch`。
- range 越界或非法会标记无效，不会崩溃。

## 5. 解码行为

- `decode()` 每次从 buffer 中取出所有完整帧，返回消息列表；未完成尾字节保留。
- `raw` 是取出的帧字节（若 `includeDelimiters=false` 则是去掉起止符后的字节）。
- `parsed` 是字段名到值的映射。数值类型映射为 `qulonglong`/`qlonglong`/`double`/`bool`/`QString`/`QByteArray`。
- `id` 非空时写入消息的 `protocolId`；为空时 ChannelService 会填适配器 ID。

## 6. 编码行为

`encode()` 的输入：

- `rawHex`：十六进制字符串，直接作为帧字节，绕过规则。
- `raw`：`QByteArray`（或可转换值），直接作为帧字节。
- 普通字段映射：按 `fields` 写入。

帧尺寸推断：

1. `fixed` 使用 `framing.size`；
2. `lengthField` 至少覆盖长度字段和所有字段；
3. `delimiter` 至少覆盖 start 和所有字段；
4. 输入中的 `frameSize` 可以强制尺寸；delimiter 模式还支持 `payloadSize`。

随后：

- 写入 `start`、字段、`end`；
- 根据 `checksum` 计算并写入校验值；
- lengthField 模式最后回填长度字段。

编码限制：delimiter + 末尾校验的组合需要显式设置合适的 `offset`，避免覆盖 end 分隔符；复杂编码建议使用 C++ 协议插件或 `rawHex`。

## 7. 完整示例

### 7.1 定长 + sum8

`plugins/json_protocols/json_sensor.json`：

```json
{
  "id": "json_sensor",
  "name": "传感器定长帧",
  "version": "1.0.0",
  "framing": { "type": "fixed", "size": 8 },
  "fields": [
    { "name": "deviceId", "label": "设备编号", "offset": 0, "size": 2, "type": "uint16", "endian": "big" },
    { "name": "temperature", "label": "温度", "offset": 2, "size": 2, "type": "int16",
      "endian": "big", "scale": 0.1, "unit": "C" },
    { "name": "status", "label": "状态", "offset": 4, "size": 1, "type": "uint8" },
    { "name": "flags", "label": "标志位", "offset": 5, "size": 2, "type": "uint16", "endian": "big",
      "bits": [
        { "name": "enabled", "label": "启用", "bitOffset": 0, "bitSize": 1 },
        { "name": "mode", "label": "模式", "bitOffset": 1, "bitSize": 3 },
        { "name": "alarm", "label": "告警", "bitOffset": 4, "bitSize": 1 }
      ] }
  ],
  "checksum": { "type": "sum8", "offset": 7, "range": [0, 7], "field": "checksum" }
}
```

示例帧 `00 01 00 FA 01 00 00 FC`：

- deviceId = 1
- temperature = 25.0
- status = 1
- checksum = 0xFC

### 7.2 起止符

`json_delimiter_demo.json`：

```json
{
  "id": "json_delimiter_demo",
  "framing": {
    "type": "delimiter", "start": "AA 55", "end": "0D 0A",
    "includeDelimiters": false
  },
  "fields": [
    { "name": "temperature", "offset": 0, "size": 2, "type": "int16",
      "endian": "little", "scale": 0.1 },
    { "name": "humidity", "offset": 2, "size": 1, "type": "uint8" }
  ]
}
```

### 7.3 长度字段

`json_length_demo.json`：

```json
{
  "id": "json_length_demo",
  "framing": { "type": "lengthField", "offset": 1, "size": 1,
                "endian": "big", "includesHeader": false },
  "fields": [
    { "name": "command", "offset": 0, "size": 1, "type": "uint8" },
    { "name": "payloadLength", "offset": 1, "size": 1, "type": "uint8" },
    { "name": "value", "offset": 2, "size": 2, "type": "uint16", "endian": "big" }
  ]
}
```

帧 `02 12 34`：length=2，总帧长 3，value=0x1234。

## 8. 放置位置

- 源码目录：`plugins/json_protocols/*.json`，构建时复制到 `build/plugins/json_protocols/`。
- 运行时目录：`<可执行文件目录>/plugins/json_protocols/`。
- 不需要编译；重启程序或重新加载插件后出现在 Protocol 下拉框。
- 如果 JSON 文件解析失败，PluginManager 会记录错误并继续加载其他协议。
