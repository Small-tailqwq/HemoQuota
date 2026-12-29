# HemoQuota

在 Windows 托盘或 macOS 菜单栏查看 Codex、Claude Code 和 Antigravity 的剩余额度、用量与重置时间。HemoQuota 是 QuotaCycles 的 Blood 原生重写版。Windows 默认使用 Win32 位图和 DirectWrite，macOS 使用 AppKit、Metal 和 CoreText。

[下载 Windows x64 版](https://github.com/Small-tailqwq/HemoQuota/releases/download/v2.2.0/HemoQuota-v2.2.0-win-x64.zip) · [下载 macOS 通用版](https://github.com/Small-tailqwq/HemoQuota/releases/download/v2.2.0/HemoQuota-v2.2.0-macOS-universal.zip) · [更新日志](CHANGELOG.md)

macOS 版支持 macOS 15 及以上的 Apple 芯片和 Intel Mac，使用临时签名，未经 Apple 公证。请参阅 [Mac 使用与构建说明](macOS/README.md#中文快速上手)。

[全部版本与校验文件](https://github.com/Small-tailqwq/HemoQuota/releases/latest) · [旧版 QuotaCycles v1.2.0](https://github.com/Small-tailqwq/HemoQuota/releases/tag/v1.2.0) · [许可](LICENSE)

## Windows 快速上手

只想在本机统计 Codex 和共享周额度时，可[构建离线版](#从源码构建)，直接运行 `HemoQuota-Local.exe`。这个版本只读本机记录，未链接 WinHTTP，首次启动、定时刷新和手动刷新都不请求外部接口。文首的下载链接指向常规多服务商版。

1. 下载 Windows x64 压缩包，解压后运行 HemoQuota.exe。首次启动会扫描本机日志。
2. 单击系统托盘的血滴图标打开主窗口。如果找不到，请展开任务栏隐藏图标。
3. 右键可显示悬浮条、立即刷新或退出。主窗口的关闭按钮会将程序收回托盘。菜单语言跟随界面语言。
4. 按住悬浮条任意位置可拖动，单击可打开仪表盘。首次打开时主窗口居中，悬浮条位于右上角。

升级时请先从托盘退出旧版。HemoQuota 会沿用 `%APPDATA%\HemoQuota` 中的配置和账本，保留 QuotaCycles 的旧版数据。直接运行 `HemoQuota.exe --view dashboard` 可在启动时打开主窗口。

<p align="center"><img src="assets/hud.png" width="320" alt="迷你悬浮条演示"></p>

## 如何理解数字

| 数据源 | 显示内容 |
| --- | --- |
| Codex | 官方窗口和本地日志、按账号和模型分组的周期估算、缓存节省与消耗趋势。周期表最多显示最近 6 期。 |
| Claude Code | 5 小时和 7 天的官方使用比例、本地 Token、API 费用估值、预计耗尽时间和重置倒计时。 |
| Antigravity | 通过本机服务查询额度分组，设置中可切换第三方模型。 |
| Skydive | 按本机活动记录估算共享额度占用。 |

### Codex 的额度估算

Codex 的计价单位在中文界面称为「C 点」，英文界面沿用 Credits。剩余百分比表示整个窗口的可用额度。

在 5 小时或 7 天窗口点「标记起点」，只用这台设备上的 Codex。剩余百分比下降且本机用量增加后，应用会按这段时间的变化估算满额。点「标记终点」可锁定估算，点「改用自动」可恢复自动估算。标记保存在应用数据目录的 `codex-pins.json` 中。两个窗口独立保存，更换账号、套餐或开始新周期后需要重新标记。Windows 随定时或手动刷新更新，macOS 在测量期间还会监听本机日志变化。

- Fast（极速）的原始 Token 数不变。个人套餐按请求把 C 点乘 2，Team / Business 按 1 倍。缓存读取只计一次，推理 Token 已包含在输出中。API 等价美元按模型和实际 Token 计算，不乘 C 点倍率。
- 优先采用请求和轮次里明确的速度。缺少标签时，可使用同一线程、同一模型在请求前已生效的 `thread_settings_applied`。轮次标签晚到时会重新计价。仍然缺失或冲突的速度按 1 倍估算，界面会提示。
- 缓存命中率为缓存读取 Token 占全部输入 Token 的比例，包含缺少 C 点费率的模型。切换显示单位不会改变命中率。消耗脉动统计最近 24 小时，额度卡和模型列表按各自标注的周期统计。
- 缓存节省的 C 点按每个模型的缓存读取量、普通输入与缓存输入的单价差、速度倍率计算后相加。旁边的节省率为节省量除以无缓存时的总消耗（已用量加节省量）。费率不全时只显示可计价模型的小计，无法计算时显示「--」。
- 本期净消耗低于 5% 时，如果当前账号、套餐和主力模型至少有两期有效历史，7 天窗口用最近最多 6 个有效周期的均值作为「历史参考」。预计剩余为历史均值减去本期已用量。历史参考不会作为新样本重复计入。
- 常规模式默认沿用本机日志和 API 的整数跳档法。例如，剩余 100%→99% 到 88%→87% 相隔 12 个百分点，两次跳变之间消耗的 C 点除以 12% 即为一次满额估值。首跳前的消耗仍计入本周已用量。若未观测到 100%→99%，则假设剩余百分比向下取整，在这个例子中用本周累计消耗除以 12%。
- 从已用 5%→6% 开始，取最近最多 5 次有效单档估值的中位数。首次有效跳变前，按当前档位首次观测时的用量与比例估算。校准后同档新增消耗只扣减剩余额度，超过估算满额时剩余显示为 0，进入下一档后重新估算。
- 回跳和一次跨多档都不会新增样本。首跳可能发生在两次观测之间，跨多档时会分别用本周累计消耗和扣除首跳用量后的消耗，算出已用比例的上下限。若这个范围与官方读数对应的区间连续两次不相交（两侧各放宽 0.5 个百分点），就丢弃旧样本。重新校准前按每档首次观测的用量与比例估算，同档新增消耗只扣减剩余量。
- 小数读数、Skydive 分摊或本周计入的任何一笔用量归属不明时，沿用比例估算。多设备使用、日志缺失或上报延迟仍会影响精度。手动标记优先。
- 在主窗口顶部或托盘右键菜单切换「API 等价美元」。仅 Codex 改用 API 费用估值，Claude 和 Antigravity 不受影响。按模型、输入、缓存与输出 Token 分别计价，历史满额逐期重算。美元估值供比较使用，不是可用现金余额。
- 单位偏好保存在 `%APPDATA%\HemoQuota\codex-unit.txt`。

<details>
<summary>查看 Codex API 等价美元演示</summary>

<img src="assets/codex-usd.png" width="540" alt="Codex 美元模式的周期估值、趋势与模型分布">

</details>

### Chat / Work 混用估算和次日校正

在「设置 → Codex 共享周额度」打开「Chat / Work 混用估算」。开启时会弹出说明，之后可点「使用说明」重看。两个开关默认关闭。关掉混用估算时也会关掉各账号的在线校正。

- **混用估算**只读取本机 Codex 记录和会话目录。常规版发现同账号的会话时间落在当前观测区间时，尝试估算共享周满额。仅开启这一项不会增加网络请求。无法单独识别 Chat 扣费。自动混用估值未经校准时不计入历史均值。
- **次日在线校正 Work 用量**在常规版打开混用估算后才出现。登录 Codex 并刷新后，按账号单独开启。应用运行时按 UTC 日界线，在后台刷新时通过现有代理策略读取 `/wham/usage/plan_limit_history?days=7`。这项桌面端接口可能变动。报告未齐时约每 3 小时重试，遇到限流会延后。离线模式始终不请求历史。
- **周期归属**以周额度的重置时刻为界。先核对账号和套餐，再把带时区的报告时间换算成绝对时间。仅在服务端声明的误差范围内识别同一周期，最多允许 60 秒。起点偏差区间内有本机扣费、报告覆盖越过重置时刻或当前周只有倒计时时，保留原估算。提前重置后，旧报告只能校正重置前已经覆盖的历史区间。
- **统计区间**按服务端 UTC 日结，设置里按设备时区显示起止和周重置时间，各时刻分别换算夏令时。无法读取时区时整组显示 UTC。比如北京时间 03:00 重置，08:00 日结，重置后第一份报告只计新周期 03:00 至 08:00 的累计值。只有同一周期内覆盖完整 UTC 日的读数才能计算单日占比。
- **Work 占比**取报告截止时间 `data_as_of` 前的 `work_web`、`work_mobile` 和 `work_desktop` 合计基点，计算时保留小数，100 基点为周满额的 1%。服务端记账未完成、没有 Work 消耗或各项合计与总量不符时，不调整估值。报告可能延迟一天以上，若最近的完整报告仍未覆盖本期，设置会显示其截止时间。
- **估算满额**时，用报告截止前的本机 Codex C 点，除以同一时段总消耗扣除 Work 后的比例。扣除后至少需要 5% 的有效消耗。比方说，已消耗 30%，其中 Work 占周满额的 6%，本机用了 2,400 C，估算满额为 2,400 ÷ 24% = 10,000 C。当前额度百分比保持服务端原值，手动标记优先。其他设备、Chat、缺失日志仍会影响结果。

开关和已开启校正的账号哈希保存在 `codex-sharing.json`。校正缓存 `codex-work.json` 只保存账号哈希、套餐、周期、时间容差、截止时间、累计基点与重试时间。重置缓存会清除校正记录，保留开关偏好。

### 仅用本机记录回算 Codex 周额度

Windows 离线版 `HemoQuota-Local.exe` 双击即打开仪表盘。常规版也可传入 `--local-codex`。该模式跳过登录信息、网络轮询、其他服务商和 Skydive 分摊，只读旧账本和本机日志。界面偏好与手动标记仍按原方式保存。

```powershell
./HemoQuota-Local.exe --dump-live-summary | Out-String
```

- **已用 C 点**只计本机记录中可定价的 Codex 请求。开启混用估算后才从 `CODEX_HOME/sqlite/codex.db` 的会话目录读取账号标记和创建、更新时间，不读对话正文。目录可能含其他设备同步的记录，两个时间戳无法证明期间持续使用，也无法给出 Chat/Work 的逐笔扣费。
- **混用估算**在每次首次上升一个百分点时，取前后两次观测的中点。按本地累计 C 点对已用百分比做回归，允许目录时间段内外都存在非负的额外消耗速率。跨多档或相邻跳档间隔达到 5 小时时分段，各段独立估算起点。即使目录缺失，离线模式仍允许持续的背景消耗。
- **区间校准**为可选项。只有确定某段时间仅 Codex 消耗额度时，才需要追加 `--codex-only FROM TO`。起止时间采用带时区的 RFC 3339 格式，含起点、不含终点。参数可重复，自动启用离线模式。只使用已经结束的时段，跨重置时按周期分别核对。若某段含其他账号或归属不明的用量，则跳过该段。每期选择有效跳档最多的时段，两侧读数均须在时段内。按各档首次读数拟合斜率。若已识别出分段，局部校准只取后段的跳档。仅能确认前段时，当前满额显示「待校准」。
- 回跳不产生样本。程序按账号和重置时间合并并行日志，保留跳档前的最后一次读数。旧账本若把不同阶段的读数合并，程序会尝试从本机原日志恢复。至少需要 5 个可比较的档间变化。跳档过于规律、估值对微小误差过于敏感、拟合误差跨度超过一档或样本不足时显示「待校准」。若其他消耗和本机用量同比例变化，仅靠本机记录无法分离，自动估值可能偏低。手动标记优先。
- **分段估算**用于同一周期内每个百分点对应的 C 点数发生持续变化的情况。程序最多选择一个分界，前后两段都要有足够的有效跳档。自动估算还会检查额外消耗速率的变化能否解释这段差异。证据充分时按后段估算满额，诊断输出的 `segment_from_pct` 标明后段的首个观测档位。这个结果不能证明套餐发生了变更。分段周期不计入历史均值。
- **周额度用尽**时剩余量归零，满额沿用首次到达 100% 之前的可靠估值。同一周期内迟到的较低百分比仍可见，估算剩余量保持为零。本机累计消耗可能只占共享额度的一部分。没有可靠估值时保留已用量，满额留空，该周期不进入历史均值。
- 周期表起始日采用本机时区。诊断输出中的 `start_ms` 和 `end_ms` 为 Unix 毫秒时间。每期的 `full_c` 是周满额估值，`median_candidate_c` 是相邻完整单档消耗中位数乘 100 的对照值，不参与拟合。记录不全或净消耗不足 30% 的周期可以展示估值，但不进入历史均值。

### Claude 预测

- 优先读取有效的 WhereMyTokens 实时桥接文件，或使用本机 Claude Code 的 OAuth 授权。授权过期时请在 Claude Code 重新登录，再刷新 HemoQuota。
- 当官方用量达到 5% 且有有效重置时间时，按本周期起点至官方采样时刻的本机 API 费用估值除以已用比例，推算满额及剩余。美元金额仅供比较消耗量，多设备使用、切换账号或缺失日志会影响精度。
- 当周期已过至少 5 分钟且用量达到 5% 时，按当前周期的平均速度估算剩余时长。若重置更早，显示“先重置”。缺少官方数据时仅显示本机统计。
- 滚动估值覆盖最近 5 小时或 7 天，可能跨越官方重置点。

<details>
<summary>查看仪表盘演示</summary>

<img src="assets/dashboard.png" width="540" alt="Codex 账号学习与 Claude 周期额度演示">

</details>

## 数据和网络

常规模式可读取 v4–v6 账本，重新扫描近期日志以补齐毫秒时间和线程档位后保存为 v7。离线模式只在内存中重建，保留磁盘上的原账本。若本机仍有 `%APPDATA%\QuotaCycles\usage-index.sqlite`，应用只读查询旧版加速档位，按日志来源、秒级时间、模型和输入、缓存、输出 Token 数唯一匹配。不会把旧版用量再加一次。

为在重启后恢复自动校准，应用在账本旁的 `codex-week.json` 中保存一个账号本周的 API 额度读数、观测时间、账号哈希、套餐和重置时间。用量和费用从本机日志与账本重新计算。切换账号、套餐或周期时不会套用旧读数，重置缓存会删除此文件。

应用读取本机登录信息及用量日志，通过服务商接口或本机服务查询额度。默认仅使用本机回环代理访问外部额度接口。Windows 未配置系统代理时，严格模式也可识别启动进程的 `HTTPS_PROXY`，仅接受形如 `http://127.0.0.1:端口` 的本机 HTTP 代理。设置中的自动代理模式可能直连。配置和账本保存在 `%APPDATA%\HemoQuota`。请勿将这些文件、凭据或未脱敏的诊断输出放进公开 Issue。

## 内存与刷新

纯托盘模式只保留托盘图标、统计摘要和后台任务。打开主窗口或悬浮条才创建对应的绘图资源，关闭后释放。同一次运行中重新打开主窗口会恢复滚动位置。

Windows 会将主窗口的位置、尺寸和最大化状态，以及悬浮条的位置，分别保存在 `%APPDATA%\HemoQuota\window-positions.ini` 中。重启后或从托盘打开时，窗口在显示前恢复位置。原来的显示器断开后，窗口会移回可见区域。演示模式只在本次运行中记住位置。

后台每分钟检查本地用量。完整账本保存成功后，程序通过只读文件映射保留日志索引，下次刷新再展开。保存失败或只能写入精简账本时，程序会保留内存中的索引。首次扫描和定时刷新时，内存会短暂升高。

## 从源码构建

macOS 请参阅[构建与测试](macOS/README.md#build-and-test)。

Windows 构建需要 Windows x64、PowerShell 7、Blood 0.0.23、LLVM 23、MSVC C++ Build Tools 和 Windows SDK。将 Blood 和 LLVM 加入 PATH，或将 LLVM_BIN 指向 LLVM 的 bin 目录。

```powershell
. ./scripts/env.ps1
blood test
blood lint
./scripts/build.ps1 -GuiSubsystem
# 可选。另行生成默认离线的 target/HemoQuota-Local.exe
./scripts/build.ps1 -GuiSubsystem -LocalCodex
# 可选的离线集成测试需要 Python 3.9+
python macOS/tests/logs_test.py ./target/HemoQuota.exe
python macOS/tests/logs_test.py ./target/HemoQuota-Local.exe --offline-build
# 在 Windows 桌面用临时配置验证托盘重开、重启和悬浮条拖动
python scripts/test-window-placement.py ./target/HemoQuota.exe
./target/HemoQuota.exe --demo
```

构建脚本会运行 `blood check`，并在独立构建目录为锁定版本的 Blood UI 添加窗口显示前的定位步骤，默认选择轻量绘图实现。原始依赖缓存保持不变。需要原版 Direct3D 12 渲染器时，可用 `./scripts/build.ps1 -GuiSubsystem -D3D12`。直接运行 `blood build` 使用上游渲染器，跳过图标和应用清单处理，窗口只会在显示后恢复位置。

演示模式使用示例数据。可用以下命令导出演示图或测试指定目录的扫描速度。

```powershell
./target/HemoQuota.exe --headless-render dashboard.png --demo --lang zh --width 540 --height 1220
./target/HemoQuota.exe --bench-scan 'C:\path\to\sessions'
```

## 来源

本项目由 [Small-tailqwq](https://github.com/Small-tailqwq) 独立维护，源自 [jeongwookie/WhereMyTokens](https://github.com/jeongwookie/WhereMyTokens/tree/b858239e5fbea1a2164b8dcc1d5195ad16dc360e)。采用 [MIT 许可](LICENSE)。与上述服务商无官方关联。

## 复测内存

在 Windows x64 上执行以下命令。可省略 `-BaselinePath` 单独测当前构建。

```powershell
./scripts/measure-memory.ps1 -BaselinePath 'C:\path\to\old\HemoQuota.exe' -SecondsPerView 135 -CsvPath ./target/memory.csv
```

脚本依次启动每个版本，分别测试纯托盘、主窗口和关闭回托盘。它会复制当前配置与账本到临时目录，读取真实日志，沿用原有代理和额度查询设置。测量期间请勿操作测试实例。结束后脚本关闭自己启动的进程并清理副本。

每个阶段前 5 秒只计入采样峰值。其余样本统计私有工作集的中位数和 P95、总工作集与提交量的中位数、占整机的平均 CPU 百分比。汇总内存单位为 MiB，CSV 中的原始内存单位为字节。主窗口使用软件绘制，持续滚动时会增加 CPU 用量。
