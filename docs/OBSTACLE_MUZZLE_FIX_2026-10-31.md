# Прострел: отдельная трасса оружия, 2026-10-31

Пользователь подтвердил Teleport в установленной `0.2.9-5cc1e0557792`,
но отверг прострел. Fly/Speed ранее подтверждены им на собственном хосте;
их алгоритмы в этом изменении не переписываются. Старая программа завершена,
при продолжении работающего Aeris уже нет. Новый процесс игры PID10544
прочитан без изменения состояния: CoastalSettlementMap, local Role3,
AuthorityGameMode, ServerConnection=null, три входящих соединения.

## Подтверждённый дефект

Прежний hook обслуживал только LineTraceSingleForObjects. В реальном
GA_WeaponFire существуют две стадии: камера получает точку прицеливания,
затем Trace выполняет SphereTraceSingleForObjects от оружия. Результат
второй трассы присваивается полю попадания способности. Поэтому настоящий
mesh contact первой стадии ещё не означает, что именно он попадёт в
ProcessCombatHit. Есть также ветки непосредственного вызова Trace.

В сохранённых пользовательских выстрелах старая программа фиксировала
combat_contact_changed. Санитизированный доступный интервал
17:08:16–17:08:24 МСК содержит семь компонентных контактов, семь наблюдений
авторитетного здоровья без уменьшения и ни одного obstacle_combat_processed.
Это подтверждает отказ старого пути; не доказывает успешность нового.
См. evidence/obstacle-muzzle-before-20261031.json. Пассивный дополнительный
observer также сохранил реальные контакты с геометрией; его снимок не
используется как доказательство исправления или причинности урона.

Реальные reflected ABI и байты точного EXE проверены заново. SHA-256:
`b9ccb018c5685fd35b31caa819cfc74e6264ed8cce9b63c4179cdaa71120f38e`.
Sphere thunk: RVA0x3ea57c0,14params,409bytes,flags0x4c22403.
Callsite0x3ea5c32/e81910faff вызывает native0x3e46c50.
Дизассемблирование подтверждает radius в XMM3, complex argument5,
ignored actors6, FHitResult out8. Это другой ABI относительно line trace.
Источник: profiles/evidence/23452483-muzzle-trace.json. Поиск ссылок в
bytecode не объявляется полным доказательством всех ветвей control flow.

## Изменение

Внутри собственного синхронного fire graph разрешены отдельные ограниченные
стадии aim/muzzle с общей выбранной целью. Вторая стадия заново запрашивает
K2_LineTraceComponent от фактического начала трассы оружия; не переносит
координаты попадания камеры. Нужны действительные полномочия хоста, свежая
цель/pose, команда, FOV, диапазон до500м, живые ability/weapon/mesh и учёт
ActorsToIgnore. Blocking/component index/serial engine-результата проверяются
до копирования. Попытка muzzle учитывается однократно; её неудача аннулирует
предыдущий контакт камеры для последующего bypass.

ProcessCombatHit по-прежнему обязан получить тот же реальный reference,
component, serial и bone. Никакого ослабления combat_contact_changed нет.
Существующий bIgnoreObstacles меняется лишь в подходящем собственном вызове
и восстанавливается после него. Здоровье, величина урона, RPC и геометрия мира
не подделываются. Диагностика отличает aim/muzzle и сообщает unverified
до игровой проверки. Оба hooks отключаются при выключении режима/меню.
Без второго квалифицированного ABI возможность прострела не включается.

## Реально выполненные команды

Все команды ниже выполнялись в корне Aeris-FPV. Это UE/D3D11-проект,
поэтому Godot/Project Echo headless/OpenGL к нему не применяются.

```powershell
node tests/agent_tests.js
.\build.ps1 -BuildDirectory build\obstacle-muzzle
python scripts/inspect_session.py --pid 10544 --out build/host-session-current.json
python scripts/inspect_fire_traces.py --pid 10544 --out build/fire-traces-qualified.json
& .\build\obstacle-muzzle\Release\AerisFPV.exe --probe 3 --root build\obstacle-muzzle-probe
git diff --check
```

Node итог: exit0/121checks. Первый полный build завершился exit1:
adapter_reconnection ожидал единственную функцию после reconnect, но новая
корректная sphere fixture также квалифицировалась. Добавлен независимый сброс
её flags перед reconnect и отдельная проверка, что старый адрес не сохраняется.
Старая проверка размера каталога сохранена. Повторный полный build: exit0,
9/9CTest,5.48с; core83,adapter48,teleport38,focus21,agent121,
Windows/D3D11/DirectComposition renderer и native ABI на собственном процессе.
Read-only session audit: exit0/3samples. Fire audit: exit0,5functions,
оба callsite совпали. Probe: exit0,132valid/1invalid,ready/gameplay,
server_authority=true,15functions,5points. Probe не подключает изменяющий агент.
Diff check: exit0, только уведомление Git о нормализации LF/CRLF.

Это проверки исходников, интерфейса, ABI и чтения реального процесса.
Новый прострел с уроном в игре ещё не проверен. Наличие хоста не доказывает
пробитие; уменьшение здоровья без сопоставления со стеной тоже недостаточно.
Финальную чистую упаковку и доставку фиксирует следующая запись STATE.md.


## Чистый пакет и фактический запуск

```powershell
.\build.ps1 -BuildDirectory build\obstacle-muzzle -Package
$checkProcess = Start-Process -FilePath .\dist\AerisFPV-0.2.9-694af6501e93\AerisFPV.exe -ArgumentList @('--startup-check','2','--no-connect','--root','build\obstacle-package-startup') -WindowStyle Hidden -Wait -PassThru
& .\dist\AerisFPV-0.2.9-694af6501e93\AerisFPV.exe --probe 3 --root build\obstacle-package-probe
Start-Process -FilePath .\dist\AerisFPV-0.2.9-694af6501e93\AerisFPV.exe -ArgumentList '--verbose' -WindowStyle Hidden -PassThru
```

Package build exit0,9/9CTest,5.78с. EXE SHA-256:
`52ED4C11825F91496DC05804820F4154620155D4CC46EF25D832FD6A45048789`,
совпадает с build-manifest source694af6501e93. Startup process exit0.
Package probe exit0,131valid/1invalid,ready/gameplay/server_authority=true,
15functions,5points,PID10544. В общем PowerShell wrapper после успешных
проверок Get-Process AerisFPV не нашёл обычного работающего приложения:
этот заключительный запрос дал общий exit1. Отдельная CIM-проверка также
подтвердила отсутствие копий; затем запущен именно новый пакет,PID5412.
Время запуска по delivery metadata: 2026-10-31T15:42:53.9184744Z.
Настройки перед запуском сохранены в игнорируемом work/obstacle-delivery;
новый процесс стартовал с разоружёнными Silent/Fly/Speed. Реальные снимки
подтверждают текущий хост и live entities, не эффект нового прострела.
Пользователю отправлена просьба повторить выстрелы за препятствие. До ответа
и новых событий окончательный gameplay-результат остаётся неподтверждённым.
GUI-автоматизация и самостоятельные активные игровые эксперименты не выполнялись.


## Отказ кандидата694 и реальный non-blocking component contact

После доставки пользователь сообщил, что прострел не работает. Текущий
журнал зафиксировал20queries/0copied hits/20component_identity_mismatch,
combat0. Пассивный отдельный native observer (без вызовов функций/изменений
аргументов, результатов, памяти или ввода) поймал30последующих component
queries пользователя: return1 во всех30, mesh index==component index,
reference==component, bone20302, но flags173=0. Ни одного blocking contact
в этой выборке. Observer завершён и отсоединён. Санитизированное свидетельство:
profiles/evidence/23452483-component-touch.json.

Exact EXE BreakHitResult по0x3d36fa3 читает byte[hit+0xad], затем and1.
Следовательно, offset173 верный; неверным было требование bBlockingHit=true
для успешного отдельного component intersection. Изолированный fixture раньше
возвращал1 и не покрывал реальный результат0 — недостаток предыдущего теста.
Все старые проверки сохранены, fixture теперь воспроизводит наблюдённые flags0.

Исправление сохраняет неизменный engine FHitResult. Native success и точные
mesh/component index/serial обязательны. В ProcessCombatHit исходные два
collision bits теперь **сравниваются с реальным контактом**, как и прежние
reference/component/serial/bone. Принудительное превращение touch в blocking
не выполняется. Добавлены проверки, что flags0 действительно сохраняются,
точный контакт достигает game helper, а изменение flags после query отвергается.
`node tests/agent_tests.js`: exit0/124checks. Полный `.\build.ps1 -BuildDirectory build\obstacle-muzzle` завершился exit0,
9/9CTest,5.81с (Windows/D3D11 renderer и nativeABI включены). Игровой результат
корректировки ещё не проверен; кандидат694 отвергнут пользователем.


## Отказef45: пропущенная ветка самого оружия

Чистый пакетef45 собран9/9CTest/5.47с, startup0, probe0/129valid/1invalid,
15functions/5points/server_authority. SHA:
`B0BCE5EE74D7C0C1917506B12DDFA0E197F251C3B4FBFF233B9229BD5C40D711`.
Старый694 штатно завершён private WM_APP lifecycle IPC с проверкой PID/EXE,
без игровых input/GUI automation или принудительного завершения. Новый PID15908.
Пользователь сообщил: урона нет, с режимом прострела страдает обычный Silent.
Это подтверждённая регрессия, а не успешное исправление.

В доступной серии85component events,43наблюдения здоровья,0combat processed.
Обе trace phases проходят. Более точный разбор **самого** GA graph показал:
после BreakHitResult есть EX_PopExecutionFlowIfNot на byte4435. Его operand
совпадает с фактическим FProperty blocking local1288. Поэтому touch0 выходит
из текущего fire flow раньше IsLocallyControlled и ProcessCombatHit. В прежнем
изолированном тесте helper вызывался напрямую, без этой ветки — недостаток
модели, который теперь исправлен. Свидетельство:
profiles/evidence/23452483-weapon-blocking-gate.json. Названия VM tokens
сопоставлены с официальным [EExprToken](https://dev.epicgames.com/documentation/unreal-engine/API/Runtime/CoreUObject/EExprToken),
а позиции/operand/метаданные взяты из текущего hash-pinned runtime.

Корректировка: после положительного native пересечения и проверки точного
живого target mesh его полные engine geometry/handles/bone копируются в
результат собственного bullet query; **только в передаваемой копии** этот
контакт классифицируется как blocking endpoint выстрела. Исходный touch
buffer остаётся неизменным. Это изменение смысла коллизии одного выстрела,
которое необходимо штатной ветке оружия. Никакие новые цели, кости, позиции
попадания, damage или health не создаются. Мир/actor collision и RPC не меняются.
Повторная проверка перед combat требует точного совпадения классифицированных
flags, reference/component serial и bone. До реального native hit этот код
не выполняется. Default выключенный режим не изменяет трассировки.

Модель теперь исполняет наблюдённый blocking gate. Она отдельно подтверждает,
что исходный touch0 действительно его не проходит, выходной реальный контакт
проходит, engine contact location/initial-overlap сохраняются, подмена flags
снова отвергается. `node tests/agent_tests.js`: exit0/127checks. Чистая
упаковка и новая игровая проверка на момент этой записи ещё предстоят.


## Итог пользовательской проверкиf508

Чистый `.\build.ps1 -BuildDirectory build\obstacle-muzzle -Package`: exit0,
9/9CTest,5.70с, agent127; renderer/startup/nativeABI реально исполнены.
Пакет совпал по SHA-256 с manifest и проверенным build EXE:
`B8974787C7C2BA23F1CAC3C8A4243CDEA456092AC7C5D804807EA0B8E3364641`.
`& .\dist\AerisFPV-0.2.9-f508c3986b46\AerisFPV.exe --probe 3 --root build\blocking-package-probe`
завершился exit0,131valid/1invalid,15functions/5points/server_authority.
После штатного закрытияef45 новый пакет запущен --verbose,PID24196,
19:03:09МСК. Помощник не делал игровых выстрелов/движения/GUI automation.

Пользователь сначала сообщил, что нет убийств, затем после дополнительной
серии подтвердил «работает». Сохранённые текущие события:
188aim/muzzle contacts,94combat processed,94authoritative health decreases
ровно5HP, одна запись здоровья до0. Это настоящий урон в host-сеансе и
пользовательское подтверждение прострела; не remote-client acceptance и не
гарантия всех карт/объектов/дистанций. Санитизированные пары здоровья:
evidence/obstacle-host-accepted-20261031.json.

Пользователь заметил малый урон на большой дистанции. Дополнительное чтение
ветки BFL подтвердило: при bIgnoreObstacles=true Damage присваивается из
AmmoData.Damage и функция выходит; реальный member — DoublePropertyoffset8.
В этой серии значение5HP. Поэтому считать это доказанным штатным distance
falloff нельзя: эта ветка обходит остальные расчёты. Значение damage/health
не подменялось. Настройка повышения урона этим этапом не добавлена.
Следующий явный запрос пользователя — бессмертие и бесконечные патроны.
