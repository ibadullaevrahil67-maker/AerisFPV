# Привязка ESP к показываемому кадру — 2026-11-20

В записи пользователя 60 кадров/с от 00:57:48, на резких поворотах около
9.4 секунды, рамка неподвижного красного ящика опережает его изображение примерно
на три кадра. На остановленной камере рамка снова сходится с ящиком.
В этом окружении сдвиг скорректирован на 50 мс в рендерере. Камера и геометрия
берутся с одной временной шкалы. Живое подтверждение сеанса и объектов остаётся
обязательным. Точное совпадение на пользовательском экране требует новой записи.

# Уточнение фильтра ящиков и плавности ESP — 2026-11-20

Пользователь указал, что боевые ящики имеют красную или синюю вставку. В текущем
матче через `BP_Pickup_Drone_C.Color` измерены синие IEDW1, красные PG7VS и
жёлтые Striker VOG17M. Новая сборка пропускает первые два совпадения класса и
цвета. Из общего корпуса ящика цвет определить нельзя. Контракт и наблюдения
сохранены в `profiles/evidence/23452483-drone-crates.json`.

Рендер удерживает предыдущую подтверждённую позу до 32 мс для того же игрока,
привязывая её к текущей позиции. Если камера обновляется между построением
кадра и отправкой в оконный композитор, рамки пересчитываются перед отправкой.
Проверка на стенде не измеряет рассогласование с выводом игры.

# ESP и удаление RPG — 2026-11-19

Реализация и настройки RPG удалены. Фильтр рамок ящиков допускает три класса
боевых дронов из профиля 23452483. Для всех рамок используется одна проекция со
свежей камерой. Рамки и подписи игроков используют измеренную капсулу, когда она
доступна, поэтому временный пропуск скелета их не сдвигает.

`.\build.ps1 -BuildDirectory build\esp-combat-crates` — код 0, 16/16 CTest,
11.11 с, включая Windows/D3D11. Это проверки исходников и стенда. Отображение
в матче ещё не проверено. На момент записи Desktop-сборка не заменялась.

# Desktop обновлён и запущен a6ba6e5ccf16 — 2026-11-02

По прямому запросу пользователя установлен проверенный кандидат автопилота.
Код/EXE не пересобирались, CTest заново НЕ запускался. Начальный Git5bff2fe
чистый; только документация отличается от tested sourcea6ba6e5ccf16.
ZIP/CRC/manifest/EXE SHA проверены; Desktop EXE теперь0.2.9-a6ba6e5ccf16,
SHA CBE2A99F325DEE430CCFF5F652AB8D3D8701D55C172FFE8045F2B833DA2FBDA4.
Свежий CIM до установки: Aeris отсутствует, доступная игра17824. Старую
Aeris завершать не требовалось; игру не закрывали. Прежние Desktop файлы и
LocalAppData config сохранены в ignoredwork/install-attack-20261102T174749Z;
конфигурация при установке не изменялась. Ярлык/путь запуска прежние.

`python -X utf8 work/install_attack_candidate.py` exit0; затем freshCIM и
`Start-Process -FilePath C:\Users\levitant\Desktop\AerisFPV\AerisFPV.exe
-ArgumentList --verbose -WorkingDirectory C:\Users\levitant\Desktop\AerisFPV
-WindowStyle Hidden -PassThru`: запущен Aeris27208 без--pid. Единственная
интерактивная копия подтверждена CIM. `python -X utf8
work/verify_installed_attack_candidate.py` exit0: snapshot2026-11-02T17:48:15.964Z,
ready/gameplaytrue/27functions/game17824/automatic1qualified1unreadable0,
startup fault events0; agent_loaded/agent_ready и drone_capability наблюдены.
Начальный snapshot был data_lost/camera_stale_or_acquisition_slow, позжеready;
не считать первоначальное discovery готовым игровым состоянием. Все5intent
false в первом и проверенном ready snapshot. local_drone_readyfalse: пользователь
ещё не имел квалифицированного собственного drone control в этом снимке.
Ассистент не включал воздействия и не выполнял игровые вводы/GUI automation.

Это установка/запуск/подключение, НЕ новая приёмка автопилота, транспорта или
быстроты пути. RPG отсутствует. Пользователь проверяет полёт в своём матче;
authority собственного host этим снимком не подтверждена (server_authorityfalse).
Evidence docs/evidence/install-start-attack-candidate-20261102.json.
PID исторические, перед любым следующим запуском заново CIM. История ниже.

# Чистый кандидат a6ba6e5ccf16; Desktop остаётся dcc223 — 2026-11-02

Функциональный checkpoint a6ba6e5ccf166ce37bc8974bb6ce67b70bc97671.
`.\build.ps1 -BuildDirectory build\attack-allies-release -Package` реально
exit0,16/16CTest/9.44с; WindowsD3D11/DComp/layered/nativeABI/native17182checks.
Новый EXE0.2.9-a6ba6e5ccf16 SHA256
CBE2A99F325DEE430CCFF5F652AB8D3D8701D55C172FFE8045F2B833DA2FBDA4.
Проверен отдельный portable ZIP7files/CRC/EXEmanifestSHA; распакованный EXE
--probe1 --no-connect из собственной папки/isolatedroot реально exit0.
Никаких игровых воздействий/GUI/новойinteractiveкопии не было. FreshCIM до/после
наблюдал единственный прежний DesktopAeris14204 и game13460. Desktop EXE всё ещё
0.2.9-dcc223b636da с прежним SHA0B9BF13FE8D6991DE4EE70E381CA10C210BF91D852230D6D8253B8BBCE8A7A42.
PID исторические: перед следующим запуском снова CIM.

В кандидате attack/intercept/vehicle geometry/быстрый planner/союзники.
Реальные атака/отсутствие раскачивания/ускорение пути/FPS пока НЕ приняты.
RPG НЕ реализован; мод/server content pipeline не установлен, исходников/SDK
пользователь не имеет. Это частично выполненное задание, не обещание RPG.
Точные команды/ограничения docs/DRONE_ATTACK_ALLIES_RPG_2026-11-02.md,
результаты docs/evidence/drone-attack-allies-release-20261102.json.
История ниже сохранена.

# Кандидат скоростной атаки/транспорта/союзников — 2026-11-02

Начальный e70e320 чистый. По новому запросу реализован attack-mode вместо
terminal hold в реальном drone Tick; inertia-aware intercept/полная выбранная
скорость, vehicle body bounds/velocity вместо seat root, исключение выбранной
машины из obstacle sweeps, heap/intra-Tick sweep cache/ранний A*. Добавлен
«Автопилот дрона → Союзники»: ввод/изменение/удаление/сохранение, host/request/
command/live Tick exclusion. Silent/ESP/Teleport/survival/network не переписаны.

`.\build.ps1 -BuildDirectory build\attack-allies` последовательно compilerFAIL,
14/16FAIL, затем16/16exit0/9.56с,16/16exit0/9.47с и16/16exit0/9.49с после
новых проверок. Native17182checks, Node navigation29618/drone3205/agent151;
D3D11/DComp/layered/nativeABI и прежние tests сохранены. Скорости39.94–40м/с
только в открытых численных attack-моделях. Модель route queries−9.5%, door/
roofed-dead-end arrival быстрее; чистое CPU ускорение Node НЕ доказано.
Реальная атака/вертикальная устойчивость/ускорение в игре ещё не приняты.

RPG НЕ реализован: пользователь имеет in-game host, но нет исходников/SDK;
проверенный pipeline нового сетевого оружия/cooked client resources отсутствует.
Read-only loaded-object audit exact gameSHA подтвердил5UAZ/SkeletalMesh roots,
но не нашёл готовый RPG (не доказательство отсутствия во всех packages).
GUI/ввод/активные воздействия не применялись. Старый Desktop dcc223b636da/
Aeris14204 и игра13460 наблюдались CIM, не закрывались; PID исторические.
Desktop EXE SHA по-прежнему0B9BF13FE8D6991DE4EE70E381CA10C210BF91D852230D6D8253B8BBCE8A7A42.
Кандидат пока не установлен; финальный clean build будет записан отдельно.
Подробности docs/DRONE_ATTACK_ALLIES_RPG_2026-11-02.md. История ниже сохранена.

# Запуск Desktop dcc223b636da — 2026-11-02

По прямому запросу пользователя запущен прежний проверенный Desktop EXE, без
изменений кода/бинарника и без новых build/CTest. Начальный Git09aa981 чистый;
manifest и SHA0B9BF13FE8D6991DE4EE70E381CA10C210BF91D852230D6D8253B8BBCE8A7A42
совпали. FreshCIM: Aeris отсутствует, единственная доступная игра9920.
Start-Process Desktop/AerisFPV/AerisFPV.exe --verbose без--pid, Hidden:
Aeris14204, единственная интерактивнаякопия подтвержденаCIM.
Snapshot16:05:02.793UTC ready/28functions/gamePID9920/auto1qualified1,
controlled_soldier_unavailable/gameplayfalse, все5intentfalse, startup faults0.
Это запуск/нахождение игры, не новая проверка gameplay/ВХ/автопилота.
Evidence docs/evidence/start-dcc-20261102.json. История ниже сохранена.

# Подключён новый Desktop Aeris dcc223b636da — 2026-11-01

По прямому запросу пользователя подключена ранее проверенная сборка с ящиками.
Код/EXE не пересобирались, CTest заново НЕ запускался. Начальный32aaf39 чистый,
код дерева совпал с tested dcc223b636da. Новый EXE SHA256
0B9BF13FE8D6991DE4EE70E381CA10C210BF91D852230D6D8253B8BBCE8A7A42.
Свежий CIM: стараяDesktopc75/Aeris30192, game23876доступен/9884недоступен.
Read-only --probe2 isolatedcrate-configtrue exit0/ready/1valid1invalid/
15crates/28functions/23876. Число ящиков динамическое, это не фиксированные31.

СтарыйFlyfalse/droneinactive; PID/path/hash/private endpoint и свежий snapshot
проверены. `python -X utf8 work/finish_crate_update.py --pid30192
--build0.2.9-c75b5aa0f0cd --exe Desktop/AerisFPV/AerisFPV.exe` exit0 — штатный
stop handshake, безforcedkill/игровых вводов. СтарыеDesktopфайлы/config сохранены
в ignoredwork/connect-dcc223b636da/desktop-backup. Desktop EXE/manifest/quickstart
обновлены. Ярлык «Aeris FPV» продолжает указывать на тот же путь безстарогоPID.

Запуск Desktop/AerisFPV/AerisFPV.exe --verbose (автоPID): Aeris17272, единственная
интерактивная копия. Snapshot19:43:25.975UTC ready/gameplaytrue/28functions/
23876/auto candidates2 qualified1 unreadable1; agent_loaded/ready наблюдены,
startup fault events0. В позднем snapshotSilenttrue, прочие4intentfalse; команды
включения функций ассистент не отправлял. Первое состояние записано в evidence.
Новая игровая картинка/полёт не проверялись. Ящики включаются отдельно в
ВХ→Элементы→«Ящики с дронами». История ниже сохранена.
Evidence docs/evidence/connect-drone-crates-20261101.json.

# Исходники рамок ящиков проверены — 2026-11-01

Функциональный dcc223b636da, новый EXE из чистого checkpoint:
`.\build.ps1 -BuildDirectory build\drone-crate-esp` exit0/16из16/11.05с,
WindowsD3D11/DComp/layered/nativeABI/11212nativeguidance сохранены.
Новый read-only probe3 isolatedconfig esp_drone_cratestrue exit0/ready,
67valid1invalid/game23876/31ящик/5objectives. Probe1 false exit0/1valid1invalid/
0ящиков/5objectives. Короткие пробы, не длительная игровая приёмка.
Все ящики — отдельно от Entity/aim/teleport/drone targets; их геометрия читается
лишь при включённом display flag. Переключатель ВХ→Элементы→«Ящики с дронами»,
нейтральная золотистая рамка. Визуально просмотрен own-renderer menu-1.png.

Autopilot/agent/bridge/Silent/gameplay изменения отсутствуют; исходный Desktop
Aeris30192c75 продолжаетработать, игране закрывалась. UserпросилисходникCodexдруга,
поэтому новаяinteractiveкопия/обновлениеустановки не делались. ТочкиA–Eпять,
количествоящиков не фиксируется по точкам. Новая картинка в реальном матче
ещё не принята. Evidence docs/evidence/drone-crate-esp-checks-20261101.json,
док docs/DRONE_CRATE_ESP_2026-11-01.md. История ниже сохранена.

# Добавлена ESP-категория ящиков дронов — 2026-11-01

Запрос: рамки ящиков с дронами и обновлённые исходники для Codex друга.
Autopilot принят пользователем как работающий; agent/bridge/aim/flight неизменны.
ВХ → Элементы → «Ящики с дронами», по умолчаниюoff, сохранение, нейтральная
золотистая рамка, общие style/range/distance; пустые/скрытые/stale исключаются.
Отдельный Snapshot::drone_crates не входит в gameplay targets. Чтение геометрии
опционально по display-флагу, нет постоянной полной нагрузки при выключенной опции.

FreshCIM: game23876доступен,9884недоступен, старыйAeris30192Desktopc75бработает.
Read-only reflection exactEXE подтвердил BP_Pickup_Drone_C и owned StaticMesh912,
Count944/MaxCount960. Первые4IEDW1 — лишь один тип; ещё22FPVPG7VS и5Striker в
дополнительном снимке, все используют S_FPV_Box_Opened. Общее число не зафиксировано,
A–E не подменяются фиктивными ящиками. Evidence profiles/evidence/23452483-drone-crates.json.

build.ps1 build/drone-crate-esp: compilerLONG/int FAIL, затем15/16RendererFAIL
нанижней строке UI140%; layout исправлен безослаблениятеста, затем16/16exit0/11.50с.
Последний opt-in флаг acquisition ждёт финального clean build и read-onlyprobe.
Подробности docs/DRONE_CRATE_ESP_2026-11-01.md. Старые файлы/билды сохранены;
исходныйsoftware не заменялся, игра не закрывалась. История ниже сохранена.

# Доставлен c75b5aa0f0cd на рабочий стол — 2026-11-01

Clean `.\build.ps1 -BuildDirectory build\recovery-release -Package`: exit0,
16из16/10.05с, sourcec75b5aa0f0cde344add790ef3db50cf6e46e743f. Native11212checks,
bridge20checks/3actual own-childload/fault/cleanup/reload/native detach/reload,
WindowsD3D11/DComp/layered/nativeABI сохранены. Это не новая игровая приёмка.
EXESHA91D930BDFEEBACF1619E9ACC4AB28E131DF0A5AF2EF660F88E9E77FD636A8A43.
ZIP36775709bytes/SHA6ED2DF67D02630B6EFDCC926870C27447A253951DC479D0029186551FE49709D,
6entries/CRC/EXEmanifestSHA проверены. Read-only automatic probe без--pid exit0,
кандидаты2/qualified1/unreadable1, ready/game30744/28functions,gameplayfalse.

Desktop/AerisFPV обновлён проверенным portable; прежние6файлов/config/ярлык
сохранены в ignoredwork/recovery-delivery/desktop-before-c75b5aa0f0cd. Из DesktopCWD
установленный EXE --probe1 --no-connect --root<isolatedbuild> реально exit0.
Создан «Aeris FPV.lnk» на правильную папку, --verbose беззакреплённогоPID.
СвежийCIM безAeris,30744доступен/9884недоступен; запущен единственныйAeris30192.
Snapshot18:38:31.788UTC ready/28functions/PID30744/automatic2/1/1,gameplayfalse,
allintentionsfalse. Вживойматч/движение не входили. Настоящая game-agent загрузка
ждёт qualified living context; own-child regression не выдавать за gameplay.

Новые полёт/долговременная устойчивость и ВХ друга НЕ приняты. Новый архивдруга
содержалc77b, не72eb; другу заменить прежнюю папку новой поставкой. renderer72eb
сохранился безнесвязанныхпереписок. Дополнительные runtime библиотеки не нужны.
Документы: docs/RECOVERY_NAVIGATION_2026-11-01.md,
 docs/evidence/recovery-navigation-release-20261101.json. История ниже сохранена.

# Кандидат подключения и обходов — 2026-11-01

Начальный400e98e чистый. Новые логи: у владельца72eb access violation -> forever
retired; Desktop/AerisFPV точно72eb, но automatic PID блокировался orphan9884.
Друг в новом Aeris-logs(2).zip по-прежнемуc77b (не72eb):10502/3432/1910timeouts,
0GPUerrors и2accessviolations. Новые исправления пока не приняты в игре.

Добавлены qualification по readable handle/module/EXEhash до разрешения ambiguous,
автозагрузка disarmed agent и автоматический retry после штатной очистки, backoff.
Обычная потеря identity/possession при чтении не убивает весь агент; настоящая
ошибка disarm+cancel one-shots, stack/thread влоге, reconnect. Всё runtime встроено,
скачивание при запуске не требуется. Desktop старые файлы будут сохранены при выдаче.

Drone incremental bounded A* / multi-segment path / выход назад из крытого тупика /
повторный поиск / coarse-fine / budget-unknown; прежниеforces/attitude/F9 сохранены.
Из read-only reflection exact EXE проверены Normal/Depth/flags/Component HitResult;
малое outward воздействие разрешено только по serial-qualified contact и двум
проверкам свободного выхода. Не teleport/не отключение коллизий. Shared Node/native
модели двери/стены/крыши/тупика/закрытойкомнаты/контакта. Полёт требует user acceptance.

`.\build.ps1 -BuildDirectory build\recovery-navigation` реально exit0/16из16:
9.90с,10.81с,10.06с после последовательных дополнений. Последний bridge20checks и
3реальныхFrida loads/cleanup/reload в own child; D3D11/nativeABI пройдены. Поздние
shared budget tests/final clean package ещё впереди, не считать эти результаты их
проверкой. Воспроизведения identity и roofed-dead-end дофикса реально FAIL.
Подробности docs/RECOVERY_NAVIGATION_2026-11-01.md. Старая история ниже сохранена.

# Запущен72eb на новой игре30744 — 2026-11-01

По прямому запросу пользователя запущена та же72eb289f1842, код/EXE не менялись.
Git в начале чистый99ba7da; SHAEXE совпал сmanifest. Aeris отсутствовал; свежий
CIM показал доступный30744 и недоступныйShipping9884. Явный read-onlyprobe30744
exit0/ready/55valid1invalid/28functions. Затем проверены неизменностьPID/path
и отсутствиеAeriscopy; Start-ProcessHidden --pid30744 --verbose запустилPID30600.
Snapshot18:02:22.272UTC ready/reasonempty/gameplaytrue/28functions,
silent/fly/speed/god/ammo false. ЕдинственнаяcopyпоCIM. Это запуск/подключение,
не приёмка полёта или экрана друга. Сборка/CTest в этой операции не запускались.
Команды/результаты docs/evidence/start-72eb-30744-20261101.json.
История ниже сохранена.

# Установлен72eb289f1842; ждём новый полёт/экран друга — 2026-11-01

c77b отклонён пользователем: hover за препятствием/рывки/весьESP+FOV мигает.
Исправлен реальныйnativeFrida infinite-sentinel/plans0 дефект; native2050checks
и forceABI теперьобязательны. Ограничены attitude/скачкиangular/headingприbraking.
Журналы друга прямо показали2796timeouts/855presents/0GPUerrors. После3timeouts
за2с вывод одинраз переходит наGPUoffscreen+layered безDXGIочереди,50мс/focus/
context guardsсохранены. Исправленseed/latecameraпорядок, убрана двойнаяпроекция.

Чистая `.\build.ps1 -BuildDirectory build\native-navigation-release -Package`
exit0/16из16/8.74с, source72eb289f184294933b38656ecb3de240f57547ab.
EXE SHA F5C945E592D26C68243F009CAF56BB62CED82DB7D923CE158B9114B2811108F5.
ZIP dist/AerisFPV-0.2.9-72eb289f1842-portable.zip 36749264bytes,
SHA6942776148AF3F6D27A24471A95DBB798450A729E67384918049CA540C031883.
CRC/entries/EXEhash/extractedno-connectexit0 проверены. Новыефайлы другу выданы.

Свежийrelease read-onlyprobePID20268 exit0/52valid1invalid/28functions/ready.
СтарыйAeris23236 c77b штатнозакрыт провереннымprivateWM_APP/stop handshake,
Flyfalse/droneinactive; новыйAerisPID32036 `--pid20268 --verbose`, solecopy.
Snapshot17:51:22.089UTC ready/gameplaytrue/28functions/intentionsfalse; это не
проверка нового полёта/физическихрыков/экранадруга. Game20268 не закрывали;
недоступныйShipping9884 не выбирали. Новая пользовательскаяприёмка pending.
Команды/факты docs/NATIVE_GUIDANCE_RENDER_FIX_2026-11-01.md и
 docs/evidence/native-guidance-render-release-20261101.json.
Rawfriendlogsвignoredwork, sanitized docs/evidence/friend-render-capacity-20261101.json.
История ниже сохранена.

# c77b отклонён; native-навигация и вывод друга исправляются — 2026-11-01

Пользователь: за препятствием дрон ждёт/иногда сильные рывки; у друга мигают
весьESP иFOV. Не считать c77b принятым. Git3ce6ca5 изначально чистый; Aeris23236
--pid20268 пока остаётся c77b. Журналы сохранены read-only в ignored work/.
Native Frida17.18 воспроизвёл planned=-Infinity: time сравнениеfalse/plans0;
Node этого не выявил. Finite clock и новый native regression исправляют поиск;
2050native guidance/model checks и прежний forceABI реальноPASS. Attitude
ограничен/плавный, route heading отделён от команды торможения.

Архив друга Aeris-logs.zip прочитан: c77b6528 2796capacitytimeouts/855presents/
0deviceerrors;24824 277/11/0;12380 211/1786/0. Код hiding наtimeout объясняет
пропаданиеwholeESP/FOV; driver/DWM первопричина задержек не установлена.
Добавлен one-way layered presenter после3timeouts/2с: прежнийGPUdraw,50мс guard,
reusable readback/DIB, безDXGIочереди; предохранители focus/context сохранены.
Исправлен отказlatecameraпристаромseed и двойнойрасчётгеометриикадра.

build/native-navigation-fix exit0/16из16/8.30с после реальных FAIL regressions.
Layered hiddenfixture:3productiontimeouts, одинаковыеGPU/DIBpixels,12clearcycles,
stale reject/fullHDresize/resource reuse. Пакет/новыйзапуск ещё впереди; игровой
результат нового контроллера/вывода наПКдруга НЕ подтверждён. Подробные команды:
 docs/NATIVE_GUIDANCE_RENDER_FIX_2026-11-01.md.
История ниже сохранена.

# Запущен c77b7e89e12b по запросу пользователя — 2026-11-01

Git до операции чистый6070acb, EXE SHA совпал с manifest. CIM: доступный game20268,
второй недоступныйShipping9884 не выбирался; Aeris до запуска отсутствовал.
Read-only release `--pid20268 --probe2 --root build/start-c77b-probe-20261101`
exit0/ready/66valid1invalid/28functions/gameplaytrue. Затем свежая проверкаPID/path/
отсутствиякопий и Start-Process Hidden: c77b `--pid20268 --verbose`, AerisPID23236.
CIM подтвердил единственную интерактивную копию. Snapshot17:15:09.028UTC:
ready/reasonempty/gameplaytrue/28functions, silent/fly/speed/god/ammo intentionsfalse.
Это запуск/подключение, не проверка новой навигации/ВХ/курсора наПКдруга.
GUI/игровые вводы/активное движение не выполнялись. Код/EXE не менялись,
сборка/CTest заново не запускались. Команды/результаты:
 docs/evidence/start-c77b-20261101.json. История ниже сохранена.

# Выдан кандидат стабильности/навигации c77b7e89e12b — 2026-11-01

По уточнению пользователя задача относится к Aeris-FPV, не Arma/Hunter/Follow.
Начальный Git33474a2 чистый. Исправлены exception boundaries/menu callback,
callback lifetime/очередь/heartbeat/detach disarm, bounded GPU recovery/cursor
handoff; drone fresh momentum/body sweeps/waypoints/terminal feedback/F9.
Новые reproductions сначала реально FAIL (menu callback и cached obstacle),
затем build/stability exit0/15из15CTest/6.86с, WindowsD3D11/nativeABI сохранены.
Agent151/survival31/drone3192/navigation14125/component15/bridge7. В13численных
прогонах0коллизий;20м terminal model стабилизируется в1м за2.03с против9.17с,
это не игровой результат. Чистая `.\build.ps1 -BuildDirectory build\stability-release -Package`
exit0/16из16/7.75с, sourcec77b7e89e12b65edb153ffa1f6e7bac8319834d7.
EXE SHA E798306026D662795BA4049CE903BB571F5A5B86FD5EA6FFB2779355D1E3741F.
Portable ZIP dist/AerisFPV-0.2.9-c77b7e89e12b-portable.zip 36740942bytes,
SHA1D395526D97E5A13EBDB91BCB9469B04FC0F71B764897B85EB8202102808C852.
CRC/6entries/EXEhash/extracted no-connect probe exit0 проверены. Подробности/точные команды
 docs/STABILITY_NAVIGATION_2026-11-01.md и docs/evidence/stability-navigation-20261101.json.

Старые c772 EXE/ZIP сохранены (SHA повторно совпали). В конце Aeris33096 уже
не было, game наблюдался20268: пользователь подтвердил, что сам закрыл Aeris,
не считать это crash. Новая interactive копия не запускалась,20268 не квалифицирован
и не выбирался автоматически; второй недоступныйShipping9884 оставался.
Результат нового полёта/мерцания/курсора наПКдруга НЕ подтверждён, причина его
всехсбоев НЕ установлена. GUI/игровыхвводов/активныхэкспериментов не было.
Принятие подлёта f597/c772 историческое, новый контроллер требует приёмки.
История ниже сохранена.

# Переподключён к новой игре —2026-11-01

По запросу пользователя выполнено только переподключение прежнего c772: старый
Aeris200 был привязан к вышедшему game27556; новая доступная игра31952 квалифицирована
read-only probe2 (exit0/76valid1invalid/28functions/ready, тогда frontend). Второй
недоступный Shipping9884 остаётся, поэтому выбран проверенный PID31952 явно.
Старый Aeris200 штатно закрыт через проверенный privateWM_APP после доказанного
выхода старой игры; hash/path/endpoint проверены. Запущен тот же EXE c772 --pid31952
--verbose, AerisPID33096. Нормальный процесс подтвердил ready/28functions на
2026-11-01T15:47:41.673Z; игровой код/EXE не менялись, сборка/CTest не запускались.
Автопилот ранее принят; проверка ESP у друга по-прежнему pending. История ниже.

# Доставлен c772acecffe9; ждём проверку ESP другом —2026-11-01

Автопилот принят пользователем: «Летит и подлетает к цели» наf597. Вc772 агент/
физика не переписаны; исправлены stale ESP hold при capacitytimeout, post-draw
freshness и отсутствие защиты от двухинтерактивныхкопий, расширена diagnostics.
Clean `.\build.ps1 -BuildDirectory build\esp-timing -Package` exit0/12из12/5.27с;
instance7/core103/adapter66/session56/focus21/agent151/survival31/drone3187,
реальные hiddenD3D11moving12/timeout/nativeABI checks. Это не ПК друга.

Запущен dist/AerisFPV-0.2.9-c772acecffe9/AerisFPV.exe --pid27556 --verbose,
AerisPID200. Старый28920 штатно закрыт privateWM_APP/Flyintentfalse/stophandshake.
BinarySHA873AD182293043A3C29ABEC08E9467A0125CB6AAF424F2D2951FFA5CDD38AB81,
sourcec772acecffe931203d82dd397ad4248da96a726b. На14:48:13UTC ready/28functions,
ноgameplayfalse/frontend,presented0;0errors сstartup, не claiming gameplayESP.
Live releaseprobe exit0/137valid1invalid/28functions/frontend; extractedno-connect
probeexit0. ZIP dist/AerisFPV-0.2.9-c772acecffe9-portable.zip 36719965bytes,
SHA A150BFC4CEC51BB2DB42C83A05C06904E919692794094C6618315C13985513EA;
6files CRC/entries/EXEhash проверены, безличныхconfig/logs/PDB. Ссылка передана.
Другу закрытьстарыйAeris передзапуском. Asyncвопрос о смещении уже задан,
ответ пока pending. Если остаётся при одномэкземпляре/безtimeout — нужен его
Diagnosticreport, конкретная причина на егоПК ещё не установлена. Не выдавать
две защитныеправки за подтверждённое полноеисправление егоэкрана.

Команды/границы docs/ESP_PRESENTATION_2026-11-01.md, evidence
 docs/evidence/drone-esp-delivery-20261101.json. После package только документы;
старые принятые EXE/история сохранены. Дальше безновогоfeedback не менять агент.

# Автопилот принят; кандидат исправлений ESP —2026-11-01

Пользователь принял f5975301c71b: «Летит и подлетает к цели». Aeris28920
--pid27556 --verbose, EXE SHA CA8BBCE693F9F4715905675CC06868598F8E5C7EBD0468BBD5F1F3AC664F21CC.
Cleanpackage build/drone-autopilot exit0/11из11/5.56с. Принят подлёт, не все
препятствия/контакт/урон. Один поздний blockedfan component145918/serial88025 —
VehicleMesh/BP_UAZ3151_C. Vehicle-navigation не переписывалась после приёмки;
collision-getter metadata лишь прочитана, APIs не вызывались.

Следующий запрос — временное смещение ESP на ПК друга. После остановки подписи
сходятся; конкретная причина на его ПК пока неизвестна. Исправлены реальные
stale-surface hold при capacitytimeout и отсутствие защиты от двухкопий.
NativeMutex7checks и12movingflip/readback/timeout tests реально прошли; полный
ESPdirtybuild12/12exit0/6.12с. Последние diagnostics/post-draw guards ещё требуют
cleanpackage. Чужой визуальный результат не подтверждён. Команды/границы:
docs/ESP_PRESENTATION_2026-11-01.md. Впереди package/новыйZIP другу/проверка.
История ниже сохранена.

# Автопилот: исправляется блокировка CameraCullCollision —2026-11-01

Текущая запущенная пока7d50395701e2/AerisPID32432 --pid27556 --verbose после прямого
запроса «перезапусти пока софт». Новый game27556/hash23452483 проверен; есть второй
недоступныйShipping9884, поэтомуявныйPID. Старый28712 вышел, старыйAeris28988 штатно
закрыт privateWM_APP, безGUI/ввода/kill. На14:23:21UTC ready/gameplaytrue/renderer0errors.
7dEXE SHA75FD757796784E6C194B45C31CA399B469697779B9C6B5B8B2DFC3238F35B354.

7d устранил неверное требование transient bWorldGravitySet клиента и исправилF9poll.
Live drone readytrue/nativecapabilitytrue/387ticks774forces наблюдались, но пользователь
отклонил полёт: зависает. Range82->6м не считать успешным подлётом; поздние логи
показывают полностью blockedfan. Пассивный observer256records поймал первые4 hits
CameraCullCollision/SphereComponent уBP_TakeOff_Blackbirds_C,flags3/distance0.
Rawфайл затемперезаписанпустымobserver: не утверждатьодинаковостьвсех256. Bounded
observers закончили работу, никакойgameAPI/input/writes вobserver не было.

Новый ещёневыданный кандидат: реальные bodyAABB BoxTraceSingle/Visibility вместо
oversized sphere/allObject query, ownoperator/payload queryignore, motion/trace
telemetry, live обновление страницы. Node3187/agent151/survival31 exit0; полный
build11/11exit0/5.78с, последний telemetry-only tweak ещё требует package. Profile
Box433/15params квалифицирован на27556 read-only. Документы/evidence обновлены.
Предстоит чистая упаковка/замена7d и игровой тест; автопилот пока НЕ принят.
Затем исправить ESP у друга: при движении камеры раздваивается, после остановки
совпадает. Пока это симптом временного рассогласования, не установленная причина.

# Внутренний автопилот FPV — кандидат, 2026-11-01

Отдельная вкладка выбора ника/скорости/start/stop/F9, общий enemy roster с Teleport.
Управление scoped native AddForce текущего owned drone Tick + штатная угловая
скорость; без Windows inputs, записи координат/linear velocity и изменения
SmoothSync. Перехват цели, компенсация гравитации/инерции, sphere sweeps и
торможение. Локальное избегание препятствий, не обещание идеального маршрута.

Exact23452483 ABI прочитана. После рестарта игра PID28712; пользователь сообщил
матч с другом для проверки. Новый полёт ещё не включался. Три build.ps1
build/drone-autopilot exit0/11из11, последний5.83с:core103/adapter65/session56/
focus21/agent151/survival31/drone3183(33scenarios+3150numericalfinitechecks).
Windows/D3D11 renderer7вкладок/63pixelstates/21cachedswitches/4newinputchecks;
own-child native force ABI pointer/FName/bool/restore прошёл. Development probe
exit0/27functions/138valid1invalid, но тогда вне матча,drone.readyfalse.

Команды/механика docs/DRONE_AUTOPILOT_2026-11-01.md. Впереди чистая упаковка,
штатная замена887/AerisPID29640, qualification собственного дрона и игровая
приёмка. Затем по новому запросу пользователя проверить двойной ESP на фото
друга: не считать причиной задержку кадров или дубли объектов без проверки.
Предыдущий принятый бинарник и вся история ниже сохранены.

# Переподключён после краша; ZIP для друга —2026-11-01

Старый AerisPID21692 оставался с --pid25940, игра перезапустилась PID27972. Авто-probe без--pid exit0/107valid1invalid/ready/21functions подтвердил новую игру. Старый процесс программы штатно завершён через проверенный private WM_APP lifecycle после доказанного выхода старой игры; temporary helper сначала не прочиталexitcode из-заSYNCHRONIZE-only handle, исправлено наquery+sync, повторexit0, никакогоkill/gameinput/GUI automation. Запущен тот же release887446532c83 --verbose безфиксированногоPID, AerisPID29640; CIM путь/аргументы проверены. На12:43:12.485UTC ready/reasonempty/gamePID27972/21functions/Role2remote,renderer7964presented/device_errors0,0agent/script/renderer/attach errors с последнегоstartup. Следующий краш специально не провоцировался. Сама причина игрового краша не установлена; подключению мешал старый pinnedPID.

Для передачи подготовлен dist/AerisFPV-0.2.9-887446532c83-portable.zip (36669316bytes), ZIP SHA C9F9FB9E0BC7A80AA99B84CE63442F4F1CE43A6D8CD48D2F9E1E1CFB074C2CD5. Внутри EXE/краткая инструкция/manifest/3license-notice файла, безличныхконфигов/logs/PDB. CRC и SHA EXE внутри проверены, распакованныйEXE --probe1 --no-connect exit0, dumpbin подтвердил21системнуюDLL. Игровойкод/EXE не менялись, полнаясборка/CTest заново не запускались. Инструкция docs/PORTABLE_QUICKSTART_RU.txt, точные команды docs/RECONNECT_PORTABLE_2026-11-01.md, свидетельство docs/evidence/reconnect-portable-20261101.json. Бинарник остаётся887/source887446532c8369602cbfb21fffc19fb68cd7dcc8/SHA1186C2DF39EDBDCF24D0C1CD2E3DDE7942C5A89099AAA0F886A0F9BF194DEDCB. История и прежние пределы приёмки ниже сохранены.

# Подключён scoped range до500м —0.2.9-887446532c83,2026-11-01

Реальная trace range расширяется на время собственного графа и затем восстанавливается. Source 887446532c8369602cbfb21fffc19fb68cd7dcc8, dist/AerisFPV-0.2.9-887446532c83/AerisFPV.exe SHA1186C2DF39EDBDCF24D0C1CD2E3DDE7942C5A89099AAA0F886A0F9BF194DEDCB совпал с manifest; программаPID21692 --pid25940 --verbose. Чистая `.\build.ps1 -BuildDirectory build\shot-range -Package` exit0/10из10/5.65с,core103/adapter60/session43/focus21/agent151/survival31,Windows renderer/nativeABI/startup. Releaseprobe exit0/120valid1invalid/ready/21functions/4дрона/Role2remote. Старыйf4/PID2140 штатно завершён приground/Flyoff безGUI/gameinput/kill, новый запущен без дубликата. После release менялись только документы.

Пользователь подтвердил дальние попадания, но уточнил: проверял лишь больше100м; считает, что500м тоже должны работать. Повторно проверять край пока не стал. Нативный движок реально записал aim rays500м; muzzle rays продолжают обычную коллизию и короче при ближайшем хите. В этой серии выбранные цели/health decrease достигли185.54м; активный временный range восстановлен, ошибокagent/script/attach/renderer/restore0. Пассивный60sec OnRep_Health observer exit0/20native уведомлений здоровья, в том числе по выбранным целям, отсоединён. Это реальное наблюдение replicated data, но не исключительная причинность выстрела среди других игроков. Не писать, что урон ровнона500м доказан:500м фактическая длина луча, игровая приёмка/сниженияHP есть только на измеренной более короткой дистанции. Данные docs/evidence/shot-range-runtime-20261101.json, механизм/команды docs/SHOT_RANGE_2026-11-01.md. Новых недоделанных правок нет; граница500м и сохранение переключателей между матчами остаются непроверенными в игре. Исторические записи ниже сохранены.

# Silent500м: scoped engine range — кандидат,2026-11-01

Пользователь явно попросил работу Silent на500м после приёмки попаданий по дронам. Найдены настоящие TraceMaxDistance1168/Float4 и два script reference2430/2934 в7007byte графе. Новый путь на время собственного синхронного графа расширяет поле до выбранной дальности<=500м и восстанавливает после последнего вложенного Trace. Только Silent без прострела, реальные engine rays/collisions/damage не подделываются. Класс/поле/ссылки/ability/weapon/ownership/freshness квалифицируются; старый host-прострел не переписан. Добавлены пассивные записи фактических длин двух native traces и отдельные последующие health observations с меткой replicated_client_health дляremote, без заявления исключительной причинности.

Node151/survival31 exit0. Новый дальний fixture сперва не прошёл, потому что прежняя модель уже baseline500; для нового сценария поставлены измеренные native100м. `.\build.ps1 -BuildDirectory build\shot-range` exit0/10из10/6.41с, core103/adapter60/session43/focus21/agent151/survival31, Windows renderer/nativeABI/startup. Чистый package/замена текущейf4d94a109154/PID2140 и игровой дальний урон ещё впереди. Нельзя считать500м рабочими до наблюдения настоящих лучей и результата пользователя/health. Подробности docs/SHOT_RANGE_2026-11-01.md. Исторические записи ниже сохранены.

# Дроны приняты пользователем —0.2.9-f4d94a109154,2026-11-01

Новая сборка запущена PID2140 --pid25940 --verbose. Пользователь подтвердил ВХ «Да, отображаются правильно» и затем «попадания тоже работают» для Silent по дронам. Расстояние не назвал; это пользовательская приёмка, не собственное измерение серверногоHP/500м. Sourcef4d94a109154d708d17bfc6818d722ec682bf411, dist/AerisFPV-0.2.9-f4d94a109154/AerisFPV.exe SHA E8807B5A73C86FBF31DC1785A7931142F78E5A1369953300E4A9094A5D36B245 совпал с manifest. Чистый `.\build.ps1 -BuildDirectory build\drones -Package` exit0/10из10/5.90с,core103/adapter60/session43/focus21/agent137/survival31,WindowsD3D11renderer63pixel/nativeABI/startup. Releaseprobe exit0/121valid1invalid/3дрона/ready/21functions. После2отказов штатный helper завершил9d1 приmode1/Flyfalse, не ослаблялся. Agent drone_geometry_readytrue; новых функциональных изменений после release нет.

На вопрос о500м и затем о>500м проверено read-only именно текущее собственное оружие: GA_WeaponFire_AK-12_C.TraceMaxDistance100м,FloatProperty1168size4,Role2remote. Отвечено: обычный Silent без прострела/drone Silent ограничены реальной трассой оружия;500м в меню — дополнительный фильтр выбора. Host-прострел солдат не расширен на дроны и не переносится на remote. Проверенного режима >500м сейчас нет; точный server hard limit этим не измерен. Пользователь пока спросил о возможности, расширение дальности не реализовывалось. Новая катка/сохранение переключателей с прошлого запроса ещё ждёт пользовательского перехода. Свидетельства docs/evidence/drone-runtime-20261101.json и docs/DRONES_2026-11-01.md. История ниже сохранена.

# Дроны: новая категория в Silent Aim и ВХ —2026-11-01

Пользователь попросил отдельное включение дронов в Silent и ВХ, уточнил «рамку и дистанцию». Реализованы два независимых переключателя, defaultoff. Reader получает настоящий FPVDrone health и мировые Body bounds; FPVDrone включает BP_Spectator, камеры явно исключены. Bounds layout264/288/312 закреплён63bytes реального KismetSystemLibrary.GetComponentBounds, проверяется reader/agent. В момент выстрела перечитываются текущий корпус/центр, здоровье/владелец/команда/serial. Союзников не наводит, в ВХ show_allies общий. Нормальный игровой ray/damage дрона сохранён; солдатский прострел на дроны не расширен. Soldier TP явно исключает drone entities. Подробнее docs/DRONES_2026-11-01.md.

`node tests/agent_tests.js` exit0/137, survival31; `.\build.ps1 -BuildDirectory build\drones` exit0/10из10CTest5.67с, включая Windows/D3D11 renderer/nativeABI/startup. Добавлены ещё2новых теста исключения дрона из soldier TP, ожидают package прогона. Probe development dirty exit0/119valid1invalid/ready/21functions/3дрона, текущая игра PID25940remoteRole2, не host. Чистая упаковка/замена нормальной9d1 (PID9984) и игровой результат ещё впереди. Новое GUI/game input помощником не выполнялось. Старая пользовательская приёмка ников сохранена. Исторические статусы ниже.

# Доставлена0.2.9-9d1ff493d136; подписи приняты —2026-11-01

Пользователь подтвердил «Всё видно правильно» для белых ников и увеличенной подписи «СЫН ШЛЮХИ» над текущими операторами дронов. Союзные подписи управляются общим show_allies. Новую катку пользователь проверит позже; сохранение выбранных функций на реальном переходе пока не объявлено подтверждённым. Код ContextPolicy исправлен, тесты сохраняют все намерения в одном процессе и продолжают отменять одноразовые TP. Перезапуск приложения/игры и ошибка агента по-прежнему разоружают. Существующие владение/свежесть/authority guards не ослаблены.

Чистая `.\build.ps1 -BuildDirectory build\labels-session -Package` exit0/10из10CTest5.12с;core94/adapter54/session41/focus21/agent127/survival31, Windows/D3D11 renderer61pixel states, nativeABI/startup. Source9d1ff493d136992dcda5c12f54abdce8aed56761, dist/AerisFPV-0.2.9-9d1ff493d136/AerisFPV.exe SHA A982262B15F2B8513B82302476A20F607740801FF6ED55D52662E1DCEAA7F76C совпал с manifest. Release probe3:exit0/143valid1invalid/ready/21functions/9имён1оператор. Wrapperexit1 вызван только завершающим Get-Process при отсутствии копий после штатного завершения probe.

Нормальная программа запущена PID9984 --pid25940 --verbose; путь пакета проверен. Игра TrenchesWastelandMap,remoteRole2/server_authorityfalse. На11:47:05.515UTC ready/10имён/6операторов,renderer2128presented/device_errors0,0agent/renderer/script/attach errors в прочитанной серии. Это не host-проверка старых функций. PID не переносить после рестарта. После чистой сборки менялись только документы. Новые свидетельства: profiles/evidence/23452483-player-labels.json, docs/evidence/labels-session-runtime-20261101.json; полный отчёт docs/LABELS_SESSION_2026-11-01.md. Старые записи ниже исторические.

# Новый этап: сохранение режимов и подписи игроков —2026-11-01

Исправлен явный сброс выбранных переключателей на новой катке/персонаже в том же процессе. Startup/смена процесса/ошибка агента по-прежнему разоружают; реальные воздействия ждут нового живого владельца и полномочий. TP не повторяется. Добавлен ESP «Ники игроков», белый стиль дистанции14px, для подтверждённого текущего оператора «СЫН ШЛЮХИ»22px; союзный фильтр общий. Признак оператора — взаимная текущая PlayerState.PawnPrivate->FPVDrone->Pawn.PlayerState связь, отражённое поле800size8 проверено read-only на PID25940/exact hash. В текущем TrenchesWastelandMap пользователь remoteRole2, не host;3 взаимных drone связей наблюдены. GUI automation/игровой ввод не применялись.

Первый build labels-session exit1 на Windows small macro в новом renderer fixture, исправлено. Повтор `.\build.ps1 -BuildDirectory build\labels-session` exit0/10из10CTest5.52с:core94,adapter54,session41,agent127/survival31,Windows renderer/nativeABI/startup. Затем добавлены только диагностические счётчики ников/операторов; предстоит чистая упаковка и её полный прогон. Игровая приёмка подписей/новой катки пока не подтверждена. Подробности docs/LABELS_SESSION_2026-11-01.md. Исторические статусы ниже.

# Приняты бессмертие и бесконечные патроны —0.2.9-8a9ab159111e

Пользователь подтвердил «всё работает» после исправления видимости кнопок во вкладке «Движение»: God и infinite ammo прошли его игровую проверку на собственном authoritative host. Реальный журнал фиксирует постоянный GE_DamageImmunity handle121, рост immunity0->1 и живой собственный effect; множество native ammo-consumption branches предотвращено при настоящем MagazineAmmo30/MagazineSize30. Ошибок агента в сохранённой новой серии нет. Полная санитизированная выборка — docs/evidence/survival-host-accepted-20261031.json. Remote/все виды урона/все предметы не проверялись; временная защита других источников не удаляется, значение здоровья не замораживается.

Текущая рабочая программа PID13984, gamePID1572, запущена `dist/AerisFPV-0.2.9-8a9ab159111e/AerisFPV.exe --pid1572 --verbose`; source8a9ab159111e, EXE SHA4DF8430F86A9B3D1C0B6B0E39C6971B136E48AE7D94AAAA6BD948EF5B07138C8 совпал с manifest. Текущий запуск подтвердил ready/server_authority/21functions. Выбранный PID обходит неоднозначность второго недоступного13404; автоматический выбор при нескольких процессах по-прежнему запрещён. После рестарта PID может измениться; его нельзя переносить слепо.

Чистая `.\build.ps1 -BuildDirectory build\survival -Package` exit0,10/10CTest,5.02с, Windows/D3D11 renderer,4новых toggle checks с проверкой правой границы/статуса,nativeABI,startup,agent127/survival31. Предыдущая чистая45fecea тоже10/10/5.23с, но пользователь выявил уход новых кнопок в третий столбец; это исправлено, старый тест усилен по горизонтальным границам. Пользовательский f508 прострел и TP/Fly/Speed сохранены. При фиксации результата восстановлен исходный LF у изменённого menu.cpp; нормализованный текст строго совпал с реально проверенным8a9, это только окончания строк. Новых функциональных изменений/пересборки после принятой8a9 нет. Дальнейших незавершённых запросов на момент записи нет. Старые статусы ниже исторические.

# Новые функции: сборка проверена, игровой эффект ещё не проверен

Добавлены God через штатный постоянный GE_DamageImmunity на собственном ASC и бесконечные патроны через серверный InventoryItemInstance: реальное заполнение магазина до MagazineSize и подавление только расходов MagazineAmmo/SpareAmmo активного собственного оружия в проверенном native branch. Новые режимы разоружены при старте/загрузке/смене контроля. God снимает только свой effect handle; отдельно проверяет жизнь собственного эффекта и рост immunity tag, не перезаписывает здоровье. Изолированный тест сначала выявил ошибку учёта внешнего снятия эффекта под естественной защитой появления; проверка исправлена через GetActiveGameplayEffectTotalDuration. Новые31checks и старые127checks JS прошли.

`.\build.ps1 -BuildDirectory build\survival` реально выполнен: сначала10/10CTest5.25с, после дополнений dynamic tag resolution/PID selector10/10CTest5.30с, renderer/nativeABI/startup включены; новые4реальных UI togglechecks включены. Метки патронов меняют FName index после рестарта, теперь разрешаются по точному имени в текущем пуле и очищаются после reconnect. Добавлен явный --pid, чтобы не выбирать наугад при двух процессах игры; обычная неоднозначность без параметра сохраняется. Текущий собственный host PID1572 подтверждён read-only, PID13404 недоступен (OpenProcesserror5). Стабильный f508 был запущенPID13772 по просьбе пользователя, но не смог подключиться из-за multiple_game_processes. Следующее действие — запустить проверенный новый бинарник с --pid1572, затем игровая проверка новых режимов и чистая упаковка. Исторические записи ниже.

# Прострел принят пользователем; следующий запрос — бессмертие и патроны

Пользователь подтвердил «работает» для0.2.9-f508c3986b46, затем уточнил малый урон на большой дистанции. Реальная сохранённая серия:188aim/muzzle contacts,94combat processed (valid_target=true,engine_damage5,phase=muzzle),94authoritative health decreases ровно5HP, одно доведение здоровья до0. Это пользовательская проверка собственного authoritative P2P host; remote/все карты/все дистанции не подтверждены. Данные санитизированы в docs/evidence/obstacle-host-accepted-20261031.json. Ветка bIgnoreObstacles прямо присваивает Damage=AmmoData.Damage (реальный DoublePropertyoffset8) и выходит до остальных вычислений; малый урон здесь нельзя без проверки объяснять обычным distance falloff.

Чистая сборка `.\build.ps1 -BuildDirectory build\obstacle-muzzle -Package` exit0,9/9CTest,5.70с; core83,adapter48,TP38,focus21,agent127,Windows/D3D11 renderer/startup/nativeABI. Пакет dist/AerisFPV-0.2.9-f508c3986b46, sourcef508c3986b46a0bf1248f8f263c9975fe827b7c1, EXE SHA B8974787C7C2BA23F1CAC3C8A4243CDEA456092AC7C5D804807EA0B8E3364641 совпал с manifest и реально проверенным build EXE. Probe3 exit0/131valid/1invalid/server_authoritytrue/15functions/5points. Старыйef45/PID15908 штатно завершён после проверки Flyoff/ground; новыйPID24196 запущен --verbose в19:03:09 МСК. Активных игровых вызовов/ввода от помощника не было; стрелял пользователь. Последние принятые TP/Fly/Speed сохранены.

Новый явный запрос пользователя: после проверки добавить бессмертие и бесконечные патроны. Следующий этап — исследование настоящей серверной механики иммунитета/расхода боеприпасов; пока функции не реализованы, код ещё не менялся. GUI-автоматизация запрещена, offsets не выдумывать, новые воздействия запускать разоружёнными и с квалификацией хоста. Старые этапы ниже исторические.

# Текущий этап — восстановление оружейного blocking gate

Пакетef45d121eebb чисто собран9/9/5.47с, startup0/probe0/129valid/1invalid, SHA B0BCE5EE74D7C0C1917506B12DDFA0E197F251C3B4FBFF233B9229BD5C40D711. Он штатно заменил694, PID15908. Пользователь отверг и этот пакет: прострел не работает, с режимом ломается обычный Silent. Реальная серия:85component events aim/muzzle,43authoritative health observations,0combat calls; здоровье не уменьшалось. Найден до-combat gate в GA graph: BreakHitResult flags -> EX_PopExecutionFlowIfNot на byte4435, operand точно совпадает с локальным blocking property1288. Touch0 прерывает выстрел до расчёта. Предыдущая проверка не воспроизводила эту ветку игры.

Теперь положительное native пересечение квалифицированного mesh передаётся как blocking endpoint именно собственного выстрела: полный engine FHitResult копируется с исходными handles/bone/геометрией, только forwarded bBlockingHit=1. Оригинальный query-buffer и world/actor collision не меняются; урон и здоровье не подделываются. Контакт сравнивается с реально переданными flags/identity/bone. Добавлена exact graph metadata qualification7007/flags0x808001 и реальный gate в модели. Node127checks exit0. Чистая упаковка новой корректировки ещё предстоит; работа новой версии в игре не подтверждена. Свидетельство profiles/evidence/23452483-weapon-blocking-gate.json, дальнейшие подробности docs/OBSTACLE_MUZZLE_FIX_2026-10-31.md. Нижеследующие статусы исторические.

# Текущий этап — исправление ошибочного требования blocking contact

Кандидат0.2.9-694af6501e93 пользователь отверг: прострел не работает. Журнал:20component queries,0copied hits,20component_identity_mismatch,0combat calls. Пассивное наблюдение реальных последующих пользовательских выстрелов получило30native component results: native return1, mesh/component IDs совпадают, но flags173=0 во всех30. BreakHitResult exact EXE действительно читает bBlockingHit из173bit0; это не ошибка offset. Старое требование blocking=true не соответствует успешному component/body intersection и ранее не было покрыто моделью.

Код теперь сохраняет исходные engine flags и проверяет их точное равенство в ProcessCombatHit вместе с reference/component/serial/bone. Сам flag не подделывается; native success и точная mesh identity обязательны. Оба этапа aim/muzzle сохранены. Изолированная модель приведена к реальному non-blocking результату; добавлены проверки неизменности flags и отказа при их подмене. Node exit0/124checks; `.\build.ps1 -BuildDirectory build\obstacle-muzzle` exit0,9/9CTest,5.81с, включая Windows/D3D11 renderer и nativeABI. Пакет694 пока остаётся запущенным и не исправлен. Gameplay новой корректировки ещё не проверен. Evidence profiles/evidence/23452483-component-touch.json. Предыдущие записи ниже исторические.

# Доставлен кандидат прострела0.2.9-694af6501e93

Чистый checkpoint694af6501e93 собран командой `.\build.ps1 -BuildDirectory build\obstacle-muzzle -Package`: exit0,9/9CTest,5.78с, Windows/D3D11 renderer и nativeABI включены. Package dist/AerisFPV-0.2.9-694af6501e93, EXE SHA-256 52ED4C11825F91496DC05804820F4154620155D4CC46EF25D832FD6A45048789 совпал с manifest. Скрытый startup-check2/no-connect exit0; probe3 на отдельном root exit0/131valid/1invalid/ready/server_authoritytrue/15functions/5points. Общий PowerShell wrapper завершился exit1 лишь из-за заключительного Get-Process при отсутствии обычного Aeris; startup/probe не провалились. После отдельной проверки отсутствия копий новый пакет запущен --verbose, PID5412, 18:42:54 МСК. Живые снимки: gamePID10544, квалифицированный host, исходные настройки дальности/скорости сохранены, Silent/Fly/Speed выключены.

Пользователю отправлен запрос повторить выстрелы через препятствие с включёнными Silent и прострелом. На момент записи нового игрового результата нет. Самостоятельные выстрелы/движение и GUI-автоматизация не выполнялись. Предыдущие подтверждения TP/Fly/Speed относятся к пользовательским проверкам; новый прострел не объявлен работающим. Подробности — docs/OBSTACLE_MUZZLE_FIX_2026-10-31.md. Следующее действие — анализ пользовательских выстрелов aim/muzzle/combat/authoritative health; при отказе искать оставшийся разрыв, не ослаблять проверку контакта.

# Текущий этап — второй этап прострела, 2026-10-31

Пользователь подтвердил Teleport после доставки0.2.9-5cc1e0557792, но прострел не прошёл. Fly/Speed ранее подтверждены на его хосте и не переписываются. Найден отдельный SphereTraceSingleForObjects от оружия, который перезаписывает компонентный результат первой камеры-трассы. Добавлены второй exact-build hook, самостоятельный настоящий mesh query от muzzle, однократный бюджет и прежняя строгая проверка контакта перед ProcessCombatHit. Поддержана ветка Trace без отдельной камеры. SHA/ABI/bytecode квалифицированы по фактическому EXE и текущему PID10544. Новое здоровье/урон не подделываются. Игровой прострел нового кода пока не подтверждён.

`node tests/agent_tests.js` exit0/121; первый `.\build.ps1 -BuildDirectory build\obstacle-muzzle` exit1 из-за дополнительной квалифицированной функции в reconnect fixture; фикстура исправлена с сохранением старого assert и новой проверкой истёкшего sphere ABI. Повтор exit0/9из9/5.48с, включая Windows/D3D11 renderer, core83/adapter48/TP38/focus21/agent121/nativeABI. Два read-only audit exit0, probe3s exit0/132valid/1invalid/server_authoritytrue/15functions/5points. Новый host PID10544/CoastalSettlementMap/Role3/ServerConnectionnull/3входящих. Aeris при продолжении уже не работал; старый PID4888 не используется. Следующий шаг — чистая упаковка, запуск с разоружёнными функциями и пользовательская проверка через препятствие. Подробности и точные команды: docs/OBSTACLE_MUZZLE_FIX_2026-10-31.md. Нижеследующие записи исторические и не описывают текущий процесс/пакет.

# Текущий статус — исправление отказов TP и подключение кандидата

Пользователь на своём host-сеансе подтвердил Fly и Speed в ещё запущенной0.2.9-7af71d6e83eb. TP к игроку бывает успешным без возврата, но к точкам/некоторым игрокам не срабатывает. Основной оставшийся функциональный запрос — прострел с реальным уроном; режимы Fly/Speed не переписываются. По реальным журналам: B35/C36 отменены до engine call из-за мгновенной проверки фокуса; player40 переместился150.842м без наблюдённых movement responses за5с; player41 получил K2_TeleportTo=false при неизменном root. Добавлены bounded ожидание готовности фокуса без повторной активации и ограниченный поиск engine-accepted посадки после явного немутирующего отказа. Успешный/неопределённый перенос не повторяется. Node109checks exit0, отдельный focus unit build/run exit0/21scenarios. Полные тесты новых изменений ещё предстоят. Детали — docs/TELEPORT_HOST_FIXES_2026-10-31.md; санитизированные события — docs/evidence/teleport-host-20261031.json. Предыдущий чистый кандидат0.2.9-0abc1da15afa собран9/9,5.72с/startup0/probe0, но не запускался пользователю и уже не является финальным кандидатом. Перед заменой пользователь подтвердил: на земле, Fly выключен. Следующий шаг — чистая упаковка и запуск текущего checkpoint, затем цепочка обработки прострела/фактического здоровья. Действующее приложение пока остаётся PID10076/7af71d6e83eb.

# Проверка серверного исполнения, четыре функции не завершены

Пользователь зашёл на свой сервер. Read-only PID4888/exact SHA-256 подтвердил CoastalSettlementMap, local Role3, BP_ConquestGameMode_C, ServerConnection=null. Входящих соединений6; пользователь подтвердил посторонних игроков. Квалифицированный host-сеанс есть, изолированного матча пока нет. На предложение закрытого матча пользователь спросил «зачем?»; объяснено правило AGENTS.md о controlled movement experiments и изоляция измерений. Активные игровые эксперименты этого этапа не выполнялись.

В код добавлены live server-authority qualification/revalidation для TP/Fly/Speed/прострела и наблюдение настоящего авторитетного здоровья вокруг собственного внешнего fire graph. Remote-попытки без серверного исполнения отклоняются до изменения; серверный backend для remote этим не реализован. Обычный Silent и ESP сохранены. Сами четыре игровых результата не объявлены исправленными или невозможными. Реальные команды: node tests/agent_tests.js — первый exit1 из-за frame вместо frame.ability в новом наблюдателе, production исправлен, повтор exit0/102checks; `.\build.ps1 -BuildDirectory build\authority-fixes` exit0,9/9 CTest,4.93с, включая Windows/D3D11 renderer, core83/adapter44/TP38/agent102; `python scripts/inspect_session.py --pid 4888 --out build/host-session-qualified.json` exit0/3samples; build/authority-fixes/Release/AerisFPV.exe --probe3 с отдельным root exit0/139valid/1invalid/14functions/server_authoritytrue/gameplaytrue. Probe не подключает изменяющий агент. Кандидат0.2.9-333bc02c16af-dirty остался в build, действующий пакет0.2.9-7af71d6e83eb и PID10076 не заменены. Полные команды, наблюдения, изменения семантики и незавершённая работа — docs/AUTHORITY_WORK_2026-10-31.md. Следующий шаг — активная проверка engine-path в контролируемом матче; результаты хоста отдельно от remote.

# Ожидание собственного P2P-матча, 2026-10-31

Пользователь подтвердил: LAN-запуск Dedicated Server также не виден ни в одной из трёх категорий. Смена bind-адреса проблему не решила, причина регистрации остаётся неизвестной. В официальном объявлении разработчика найден рекомендуемый для домашнего ПК путь — P2P-хостинг из самой игры. Пользователю предложено создать собственный матч без посторонних и появиться солдатом; результат ещё ожидается. Ненужный собственный Dedicated Server PID19364 остановлен после проверки идентичности. Первая немедленная CIM-проверка ещё видела процесс и завершила команду exit1; отдельная повторная проверка после2с завершилась exit0: процесса и listener17877 больше нет. Игровые воздействия, GUI-автоматизация, новые сборки и тесты в этом уточнении не выполнялись. Полные наблюдения и источник — docs/LOCAL_SERVER_LAB_2026-10-31.md. После создания матча нужно read-only подтвердить реальный host-сеанс; результат хоста не переносить на удалённого клиента.

# Проверка видимости локального сервера, 2026-10-31

Пользователь сообщил: Aeris FPV Local Lab отсутствует во всех трёх категориях браузера. Loopback listener не считается успешной публикацией. Для проверки гипотезы о привязке остановлен только проверенный собственный PID28680; тот же EXE с повторно проверенным SHA-256 перезапущен на подтверждённом локальном адресе192.168.1.151:17877, новый PID19364. Живой процесс и LAN UDP listener реально наблюдены после15с и повторно. Журналы по-прежнему пусты. Регистрация/видимость/подключение не подтверждены; пользовательский результат повторного обновления списка ожидается. Сетевые настройки Windows, VPN и firewall не менялись; GUI-автоматизация не применялась. Игровой код и пакет0.2.9-7af71d6e83eb не менялись. Команды и ограничения дополнены в docs/LOCAL_SERVER_LAB_2026-10-31.md. Прежние9/9 относятся к предыдущей реально выполненной базовой регрессии, нового прогона в этом уточнении не было.

# Продолжение — локальный сервер, 2026-10-31

Пользователь подтвердил готовность перейти на собственный сервер. Исходные изменения STATE.md и диагностического обзора сохранены без изменения содержимого в checkpoint 0fa38c5. Запущен отдельный Dedicated Server Build23454197 с проверенным прежним SHA-256, PID28680, фактически наблюдён UDP127.0.0.1:17877. Имя в отдельной lab-конфигурации — Aeris FPV Local Lab; training/conquest, до двух игроков. Подключение клиента, загрузка настроек мира и gameplay ещё не подтверждены. Сервер оставлен работающим для подключения пользователя. GUI-автоматизация и игровые воздействия не выполнялись. Команда `.\build.ps1 -BuildDirectory build\release-final` реально завершилась exit0,9/9 CTest,5.06с, включая Windows/D3D11 renderer и startup без подключения. Это базовая регрессия прежнего игрового кода; исправлений четырёх функций нет. Build0.2.9-0fa38c56777b остался в build; действующий пакет0.2.9-7af71d6e83eb не заменён, его EXE SHA-256 совпал с manifest. Полные команды и ограничения — docs/LOCAL_SERVER_LAB_2026-10-31.md. Следующий шаг — результат подключения пользователя, затем квалификация контролируемого серверного сеанса и разрешённого серверного механизма.

# Диагностический аудит, 2026-10-31

Новый запрос: исправить Bullet Noclip, Teleport, Speedhack и Fly. Выполнено только чтение кода и сохранённых журналов 0.2.9; см. docs/DIAGNOSTIC_REVIEW_2026-10-31.md. Подтверждены 22 клиентских combat расчёта без server confirmation и три возврата Teleport через сетевой обработчик за174–194мс. Новых активных проверок Fly/Speed в выбранном интервале нет. Код функций не изменён, новая сборка не выпускалась, тесты этого этапа не выполнялись. Ни одна функция не объявляется исправленной или доказанно невозможной. Дальнейшая реализация требует разрешённого серверного пути в контролируемой среде; обход проверок стороннего сервера не выполняется. Последняя бинарная сборка остаётся0.2.9-7af71d6e83eb.

# Предыдущий этап — 0.2.9, 2026-10-31

Пользователь отклонил0.2.8: «сквозь препятствия не работает»; уточнил, что нужен реальный проход земли/стен и500м. По его отдельному явному запросу наблюдал экран игры через computer-use/sky.get_window_state без любых input/activate действий. Одновременно пассивный Frida observer ничего не вызывал/не менял в игре. Подтверждены собственные mesh contacts18–99м; дальние225–230м отвергались из-за оригинальной трассы100м. Это существенный дефект соответствия ожиданию500м в режиме пробития.

У ProcessCombatHit найдены реальные10params/600bytes/flags0xcc22000/6327script. HitResult — reference/out parameter; первая попытка читать только FFrame.Locals была неинформативна. Проверенная FOutParmRec chain находится Frame+128 и сопоставляется с точными FProperty. В12 наблюдениях в т.ч. Head FName20302,blocking=true,valid_target=1,engine_damage=4.95,bIgnoreObstacles=0. Это клиентское вычисление, не серверный урон; полная причина серверного провала ещё не доказана. Evidence: profiles/evidence/23452483-combat-user-failure.json.

0.2.9: после настоящего компонетного контакта того же собственного выбранного enemy и до штатного ProcessCombatHit включается существующий аргумент bIgnoreObstacles; он восстанавливается в scratch FFrame на return. Проверяется тождество actual contact reference/component weak IDs, serial иbone, exactworldcontext/own graph, живые identity/team/owner/session. Прямых damage/health writes и ручных RPC нет. Диагностика пишет реально рассчитанный игрой Damage из out-param, но не называет его серверным успехом.

Для явно включённого режима пробития native component query реально использует настроенную длину1–500м, а не старые100м AK. Геометрический контакт вычисляет движок, оригинальный weapon-field не меняется. Это также расширяет клиентскую дальность этого режима; приём сервером не проверен. Обычный Silent без опции сохраняет штатную достижимость оружия; выбор не занимает недостижимая цель. UI показывает обе дальности. По уточнению пользователя границы500м включительно проверены: новый node tests exit0,89 checks, в том числе500м,чуть меньше/дальше, временный аргумент иout-ref chain. Старый тест сохранения100м для режима пробития заменён на проверку намеренно изменённой геометрии запроса; отдельная проверка штатной дальности обычного режима сохранена. Это явное изменение семантики по запросу500м, не ослабление ради pass.

Первый предварительный full build до последних range/UI изменений:exit0,9/9,5.28с. Финальный чистый Release0.2.9-7af71d6e83eb прошёл9/9,exit0,4.55с; core83/adapter39/teleport38/agent89. Startup2s no-connect exit0. Probe3s exit0: новыйPID29408,153valid samples,14qualified functions, gameplayfalse/controlled_soldier_unavailable. Последний разрешённый screenshot действительно показывает Server Browser, не матч.0.2.8 штатно завершена внутренней командой launcher;0.2.9 запущена PID10076. Сохранённый aim_distance_m500 подтверждён чтением конфигурации. Игровой эффект0.2.9 ещё не проверен. Последующий report checkpoint не меняет EXE; source revision бинарника7af71d6e83eb. Пользователь только что перешёл на новый сторонний сервер; перед заменой проверить свежий процесс/сеанс. Контролируемый Dedicated Server установлен и проверен loopback запуском ранее, но пользователь пока отказался подключать к нему клиента. Поэтому серверный успех/always hit не заявляется и не считается доказанной невозможностью. Следующий шаг: пользовательский результат новой0.2.9 в контролируемом матче, затем сопоставление obstacle_combat_processed и авторитетного урона. Серверный TP по-прежнему не исправлен.

История ниже.

# Текущий этап — 0.2.8, 2026-10-31

Запрос: прохождение земли/препятствий для Silent Aim. Добавлен отдельный переключатель «Сквозь препятствия», default off, сброс при startup/load/new session; совместно с Silent сохраняет только намерение через смерть того же сеанса. Рабочий клиентский путь: квалифицированный ExecuteUbergraph_GA_WeaponFire + выбранная собственным ApplySpread цель → точный native LineTraceSingleForObjects → движковый K2_LineTraceComponent настоящего mesh → копия настоящего256-byte FHitResult в результат собственного выстрела. Никаких выдуманных bone/hit, прямых health writes или ручных damage RPC. Реальный серверный результат неизвестен; игровой эффект нового пути не проверен.

Факты: read-only PID27208/EXE23452483; thunk LineTraceSingleForObjects3e824d0, callsite3e82905 bytesE85687FBFF → native3e3b060; K2_LineTraceComponent NumParms10/size369/native38b4ab0, OutHit112/size256/ReturnValue368. Evidence: profiles/evidence/23452483-obstacle-trace.json. Scope только свой synchronous fire graph/thread/weapon/ability identity, выбранный настоящий enemy, actual range иFOV; на miss/стале/смерти/смене owner/игноре цели исходный hit сохраняется. Изменяется только результат trace, не игровая геометрия/камеры/чужие выстрелы. Поддержан исследованный GA_WeaponFire line-trace path (AK-12 кандидат), другие отдельные projectile/sphere-only пути не заявлены.

Проверки: первый build exit1 — FOV индексы сдвинуты новым UI control; исправлено размещением нового элемента после прежних0..5, исходная FOV regression сохранена. Adapter fixture дополнен квалификациейgetter, reconnect теперь доказывает сброс её ставшей недействительной ABI. Второй build exit1 — старый hidden cursor fixture увидел глобальный cursor1138,624→1139,627 при неизменном lastInput; источник перемещения не установлен. Cursor production/test код не менялся и проверки не ослаблялись. Следующий полный прогон exit0,9/9,5.25с:core83/adapter39/teleport38/agent72,renderer6pages/58pixel/18tabs/2obstacle toggle checks. Снимок renderer menu-0 просмотрен; это не игровой GUI. Промежуточный clean Releaseeb1df2505c8d прошёл9/9,exit0,5.09с и не запускался пользователю. После этого global trace hook переведён на установку только при явно включённых Silent+опции+закрытом меню; при выключении/меню/stop снимается. Дополнительные node tests exit0,76 checks. Окончательный clean Release0.2.8-8db0a2b7adfb:9/9 exit0,5.34с (core83/adapter39/teleport38/agent76); startup2s no-connect exit0; probe3s exit0/ready/140valid/13functions/PID27208.0.2.7 штатно закрыта,0.2.8 запущена PID26512. Опция по умолчанию выключена; игровой эффект/серверный урон не проверены; затем контролируемая проверка пользователя. Серверный TP по-прежнему не исправлен, новые ограничения не скрыты.

Последняя выданная/запущенная бинарная сборка0.2.8-8db0a2b7adfb. Последующий documentation checkpoint не меняет EXE; бинарный source revision указан manifest. История ниже.

# Текущий этап — 0.2.7, 2026-10-31

Запрос пользователя: рабочий TP без возврата на сервере и только враги в списке.
Фильтр противников реализован единообразно в построении списка, request, bridge command и реальном игровом teleportTick. Нужны известные разные команды; союзники/unknown исключены. Старый выбор скрывается после смены команды, команда проверяется по действительному PlayerState (включая CurPlayerState пилота) непосредственно перед native call. ТочкиA–E не зависят от фильтра игроков. Фокус0.2.6 сохранён.

Первый build.ps1: exit0,9/9 CTest,4.53с; teleport/session38, agent54, остальные прежние. Это не игровая проверка списка. Финальная Release0.2.7-69b9cad46de7:9/9 CTest exit0,5.28с; startup exit0; probe exit0/ready,PID27208/144 valid samples/11characters/5points/local_team1.0.2.6 штатно закрыта,0.2.7 запущена PID12904. Пользователь на новом стороннем сервере подтвердил: в списке остались только противники («да»). Это подтверждение списка в данном матче, не устранение сетевого возврата.

Серверный TP **не исправлен**. Дополнительный read-only аудит нового PID27208, exact SHA25623452483:67 reflected server functions в классах Pawn/Controller/MovementComponent descendants/SmoothSync. Найден новый кандидат BP_Character_Base_C.ServerSetRootTransform(PelvisLocation,PelvisRotation),54 bytes script с ссылкой на собственный ubergraph. Это подтверждает существование, не семантику живого солдата и не право клиента на устойчивый перенос. Никакие такие RPC не вызывались. SmoothSync ownership snapshot во время перехода пустой, не основание объявлять постоянное отсутствие. Evidence: docs/evidence/server-movement-027.json. Следующий эксперимент — квалифицировать путь ServerSetRootTransform и физический capsule/root на собственном контролируемом хосте с server telemetry. Сторонний сервер не используется для этих экспериментов согласно исходным условиям пользователя и AGENTS.md. Устойчивое сетевое перемещение остаётся незавершённым, не объявлено невозможным.

Дополнительно найден установленный Steam Dedicated Server4269890 Build23454197, SHA25629FA1A156A99FB404B081465EC3C5BF9D44E535C93D8859A329B123D39B83341. Запущен отдельной конфигурацией/UserDir в build/server-lab, PID4224, UDP127.0.0.1:17877 реально наблюдался. Shipping logging не создал журналов. Клиентская совместимость/игровое подключение не проверены. Пользователь ответил «Пока останусь на стороннем сервере»; пустой собственный сервер остановлен. Следующий конкретный эксперимент требует его клиента на локальном сервере; не следует снова утверждать, что серверный EXE отсутствует. Проверки запуска и точные аргументы — verification/server-identification.json и server-launch.json. Последний report checkpoint меняет только документацию, бинарная ревизия0.2.7 остаётся69b9cad46de7.

История ниже. Бинарная ревизия последней поставки0.2.6 —0b9bd757ac6f; новую0.2.7 определяет dist/build-manifest.json.

# Текущий этап — 0.2.6, 2026-10-31

Пользователь отклонил0.2.5-93b22cb01205: фокус переходит в Codex, TP отменяется. Собственная Win32 API трасса его реального клика11:22:23Z подтверждает hide(menu) → null foreground → SetForegroundWindow(game)=0 → Codex; evidence: docs/evidence/focus-return-025.json. Гипотеза, что достаточно вернуть прежний порядок0.2.3, опровергнута.0.2.4/0.2.5 не считаются игровыми исправлениями.

0.2.6 передаёт foreground до hide, ждёт подтверждения принятой межочередной активации через WM_NULL (лимит100мс), при отказе/неполном keyboard focus использует краткий AttachThreadInput к проверенному game thread, устанавливает его active/focus, отделяет очереди до hide. Проверяет foreground после каждого этапа, не повторяет активацию после внешнего Alt+Tab. Ожидание отпускания и запрет TP без подтверждённого game focus сохранены. Добавлен изолированный тест12 сценариев, не активирующий реальные окна. Первый полный build.ps1 выполнен: exit0,9/9 CTest. Финальная Release0.2.6-0b9bd757ac6f собрана,9/9 CTest exit0 (5.09с), startup exit0, read-only probe exit0/ready/146 valid samples. Старая0.2.5 штатно закрыта, новая запущена PID14784. Пользователь подтвердил: телепорт выполняется, переключения в Codex больше нет, но возвращает назад. Подтверждено только в этих условиях, не во всех режимах.

Runtime запроса3: перенос223.593м в11:31:44.329Z; Character.ClientMoveResponsePacked меняет физический root на исходную позицию в11:31:44.536Z, elapsed206мс. Это уже прямое наблюдение конкретного обработчика, не предположение по совпадению времени. Остальные ручные попытки показывают аналогичные возвраты. Evidence: docs/evidence/teleport-return-026.json. Авторитетная серверная телеметрия отсутствует; устойчивый серверный TP не исправлен. Следующий конкретный шаг — найти и проверить разрешённый серверный путь солдата на собственном контролируемом хосте/сервере; сейчас такой среды у пользователя нет. Подавление клиентского response не подтверждает серверное перемещение и не реализовано.

Последняя выданная и запущенная сборка:0.2.6-0b9bd757ac6f, исходники0b9bd757ac6f94bee66c8f1586400e828fadc848; последующий checkpoint меняет только отчёт/доказательства. Точная ревизия бинарника — dist/build-manifest.json. Исследованная игра прежняя:23452483, SHA256 B9CCB018C5685FD35B31CAA819CFC74E6264ED8CCE9B63C4179CDAA71120F38E. История ниже содержит решения на момент каждого этапа; актуальный статус имеет приоритет.

# Текущий этап — 0.2.5, 2026-10-31

Пользователь отклонил0.2.4-fbb5fcee6547: при закрытии меню попадал в Codex, TP перестал выполняться. Runtime подтвердил IDs1–6: physical_input_released=true, foreground/keyboard/capture=false, teleport_cancelled(game_focus_or_context_unavailable). Порядок SetForeground до hide оказался регрессией; он возвращён к работавшему0.2.3 hide→SetForeground. Право восстановления фиксируется до hide, при владении меню фокусом; ожидание отпускания и staging запроса сохранены. Нужна новая пользовательская проверка0.2.5. Tests0.2.4 прошли8/8, но не доказали реальный игровой foreground; ошибка не скрыта.

Наблюдатели реальных movement-response RPC и прежние ограничения возврата позиции сохранены. Устойчивый серверный TP не исправлен/не подтверждён. Следующий шаг: полный Release0.2.5, startup/read-only, штатно заменить запущенную0.2.4 и проверить пользовательский Teleport. История ниже.

# Текущий этап — 0.2.4, 2026-10-31

Пользователь проверил0.2.3-5962ffd14b64 на стороннем сервере: физические локальные телепорты к игрокам/точкам происходят, затем позиция возвращается; ощущается потеря игрового фокуса. Runtime подтверждает: ID9 перенос305.997м, через1013мс точное восстановление исходной позиции; аналогично IDs10–14. Серверная причина до нового observer не доказана; устойчивый сетевой телепорт не реализован/не подтверждён.

Подтверждённое отличие от Aeris: Host немедленно закрывал меню при pointer-down, пропустив исходное ожидание held_input release. В0.2.4 добавлены ожидание отпускания, staging TP до закрытия/возврата фокуса, отмена при потере фокуса и возврат foreground до hide. menu_focus_return отделяет foreground/keyboard focus/mouse capture. Это исправление кода; пользовательская проверка фокуса ожидается.

Исследованы реальные Character.ClientAdjustPosition/ClientVeryShortAdjustPosition/ClientMoveResponsePacked (первый поиск ownerCMC был пуст). Добавлены квалификация NumParms/ParmsSize/native/flags и read-only observers только текущего владельца/6с послеTP. Они не отключают и не меняют коррекции. Журнал отделяет вызов сетевого обработчика, его реальное смещение root и независимое наблюдение возврата. UI перестаёт оставлять статус local success после наблюдённого возврата.

Первый полный прогон: 8/8, core82 adapter35 teleport/session29 agent49, Windows renderer6pages/57pixel/18tabs/5TPinput плюс4close guards и прежний native own-window fixture. Следующий шаг — чистый Release0.2.4, старт/read-only, затем пользовательский один Teleport для проверки фокуса и observer. Предыдущая выдача0.2.3-5962ffd14b64; новую определяет dist/AerisFPV-0.2.4-*/build-manifest.json. Источник game hash прежний23452483. Исторические записи ниже.

# Текущий этап — 0.2.3, 2026-10-31

Добавлены реальные одноразовые команды телепортации к выбранному живому игроку и к текущим capture-point actors A–E. Игроки — квалифицированные PlayerState/имена и текущие персонажи; точки — GameState.ControlPoints с действительными буквенными Name/Index и координатами. Штатный Actor.K2_TeleportTo вызывается на игровом потоке для собственного живого управляемого солдата, с проверкой коллизии. UI — шестая вкладка перенесённого Aeris. Запросы и адреса не сохраняются в конфигурацию. Неопределённый исход не повторяется автоматически.

По дополнительному запросу пользователя Silent intent сохраняется на смерти/возрождении в том же сеансе. Старые hooks/teleport requests сбрасываются; фактическое воздействие ожидает новый квалифицированный живой soldier. При смене PID/world/controller/GameState intent отключается. Fly/Speed не сохраняют намерение между персонажами.

Проверки до финального package: 8/8, core82, adapter35, teleport/session29, agent45, renderer6 pages/57 pixel states/18 cached switches/5 teleport input checks. Read-only PID12984: ready, objectives5, functions7, valid_samples200. Координаты A–E найдены; игровой teleport не выполнялся. Пользователь затем сообщил о новом сервере; последующий read-only audit не нашёл доступных capture-point actors. Это не доказывает постоянное отсутствие; старые координаты не используются. Серверное принятие/возврат позиции и исправление Silent после смерти ещё требуют пользователя. Следующий шаг: чистая Release0.2.3, запуск/чтение и тесты из docs/FEATURES_0.2.3.md. Предыдущая выдача0.2.2-cf59ed2e05b9; новую ревизию определяет dist/AerisFPV-0.2.3-*/build-manifest.json.

Ниже исторические записи.

# Текущий этап — 0.2.2, 2026-10-31

Исправление по отзыву после 0.2.1-01cabddbd1ab. Reader.open закрывает неполное соединение без main module; bootstrap повторяет первоначальное обнаружение после раннего старта игры; новые классы обнаруживаются инкрементально. Reset очищает function addresses/serials и измерения. Silent Aim использует проверенный Actor.Owner вместо пустого OwnerAsPawn. Команды живых неприсвоенных солдат читаются также через проверенный BP_Character_Base_C.CurPlayerState. Подтверждающие сведения и инструкции — docs/FIXES_0.2.2.md, profiles/evidence/23452483-owner-and-pilot.md.

Полная проверка после исправлений loader: 7/7, ядро82, адаптер35, агент26; дополнены ещё три проверки detach, агент29. Read-only проба текущего матча PID12984: ready, семь персонажей, в том числе реальный CurPlayerState fallback с костями. Полный цикл restart самой игры и игровой результат Silent Aim ещё не подтверждены. Собственные процессы/синтетическая память в tests — отдельный стенд.

Четыре Fatal Error разобраны: три стека через EOS, один fault внутри Vivox; первопричина и причинная связь с агентом не установлены. Игровые бинарные файлы не изменены. Следующий шаг — выдать чистую 0.2.2, обычный startup/read-only проверку и собрать результаты пользователя: restart игры без закрытия Aeris, переход солдат/дрон, AK-12 20–50 м с закрытым меню. Последняя выдача/ревизия определяется новым dist/AerisFPV-0.2.2-*/build-manifest.json; предыдущая выдача 0.2.1-01cabddbd1ab.

Ниже исторические записи.

# Текущий этап — 0.2.1, 2026-10-31

Последняя пользовательская проблемная сборка 0.2.0-5fb2999ad4f3. Подтверждены и исправлены в коде: неправильный X-FOV при реальном MaintainYFOV, отсутствие session admission, page redraw по секундному статусу, bitmap transitions во время drag, synchronous config I/O, Movement compact patch mismatch, cyan unknown entities, RGB label и per-role time. Новый MenuCanvas выполняет реальные original row/palette patches с каноническим bitmap и готовыми cache/hit regions. Полные проверки6/6, ядро82, interactive pixel states57. Реальное чтение match и FrontendMap выполнено; визуальное исправление ещё не подтверждено пользователем. Сборка/следующий шаг: выдать чистую0.2.1 и проверить перечисленное в docs/FIXES_0.2.1.md. В report/manifest пакета — exact revision/hash. Исходный Aeris не изменён.

Ниже исторические решения0.2, если не заменены текущим исправлением.

# Текущее состояние Aeris FPV — 0.2, 2026-10-30

Новый самостоятельный Windows C++20 проект. Исходный Aeris `dce7b35336bc53229a210cf11d906d6cd3319da2` не изменён. Игра Steam Build 23452483, UE 5.6.1, D3D12 подтверждён crash context. Обязателен SHA-256 B9CCB018C5685FD35B31CAA819CFC74E6264ED8CCE9B63C4179CDAA71120F38E. Последняя ранее выданная версия: 0.1.0-dc2e45f5f4e3; новая предназначенная выдача — 0.2 с ревизией в dist/build-manifest.json.

## Решения

- Выполнен именно перенос исходников меню/window/motion/themes/assets/colorpicker/RGB Aeris, а не ещё одна визуальная имитация. Происхождение — aeris/ORIGIN.json и docs/PORT_MAP.md.
- GPU backend Aeris заменяет CPU layered ESP 0.1. Раздельные acquisition/effects/render/UI потоки. Перечитывание реальной camera cache после ожидания compositor capacity; устаревшие снимки не выдаются за новые.
- Векторно-угловая математика Aeris встроена в конкретный FPV shot callback. Arma physical Rage не подключён к hitscan FPV; никаких выдуманных projectile механизмов.
- Box строится по свежим анатомическим костям, при их отсутствии — по физической капсуле. Distance/filter используют camera→root и неокруглённые метры. Реальные кости обязательны для Skeleton/Silent.
- Fly имеет приоритет над Speed, ввод нормализован и идёт через engine API после BP tick. При сбросе Flying не выполняется бесконечное принудительное переустановление.

## Подтверждённые наблюдения

Пользователь сообщил о lag/misalignment WH и слабом Speed/Fly в 0.1 на стороннем сервере. Журнал: Fly применён 19:42:38.127Z, сброшен 19:42:38.237Z; повтор 19:44:15.093Z → .210Z. Это доказывает сброс режима, но не установление его причины/серверного вызова. Появилась диагностическая native SetMovementMode hook с caller RVA; GetMaxSpeed пишет baseline/effective/modified calls, а не просто число вызовов.

Контролируемых экспериментов движения нет: пользователь подтвердил, что доступен только сторонний сервер. Новый игровой эффект и попадания не подтверждены. Устранение визуальной задержки ещё требует пользователя, несмотря на выполненные исправления кода.

Полные регрессии и read-only/game startup проверки — docs/TEST_REPORT.md. Синтетические fixtures отделены от игрового подключения. Успешная сборка не доказывает gameplay. Предварительные диапазоны движения не являются подтверждёнными сервером допустимыми диапазонами.

## Следующий конкретный шаг

Выдать 0.2 для проверки исходного меню Aeris, ESP при поворотах камеры и настоящего Silent Aim AK-12. Сопоставлять отзыв с revision/hash. По Fly mode-change caller RVA установить точный механизм сброса; физический эффект движения проверять в собственной контролируемой среде, когда она доступна. Не переносить успех хоста на remote client. Ни одна функция не объявлена полностью подтверждённой в игре.
