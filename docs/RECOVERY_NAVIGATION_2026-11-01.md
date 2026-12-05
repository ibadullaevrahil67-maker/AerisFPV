# Автоподключение и навигация — 2026-11-01

Начальное дерево чистое, HEAD400e98ee64f6. Существующие EXE/архивы сохранены.
Личные журналы перед работой скопированы в ignored work/reported-failure-20261101.
Проект Aeris-FPV, самостоятельный Windows/C++/D3D11, не Project Echo/Arma.

## Подтверждённые исходные проблемы

- Папка Desktop/AerisFPV содержала именно72eb, SHA совпал с release. Последние
  обычные запуски без--pid остановились на multiple_game_processes: доступный
 30744 и недоступный orphan9884 считались одинаковыми кандидатами. Aeris уже
  отсутствовал при начале задания; игру не закрывали.
- Собственный72eb агент в18:08:47.159UTC сообщил access violation; UI продолжал
  работать, но effects worker навсегда оставался retired. Стек старая версия не
  записала; точное место этого реального исключения не установлено.
- Новый isolated actual-agent тест уничтожает identity между snapshot иTick:
  `node tests/drone_tests.js` до исправления реально exit1 с
  `destroyed identity killed every feature`. После fail-closed qualification
  exit0/3197 checks, восстановление на следующем свежем Tick тоже проверяется.
- Новая модель roofed_dead_end_exit до исправления навигации реально FAIL
  `recovery_stuck_roofed_dead_end_exit`; исходная попытка только менять progress
  metric тоже FAIL, поскольку дрон двигался в цикле, считая это прогрессом.
- Новый архив друга Aeris-logs(2).zip содержит толькоc77b, не72eb. Пиковые очереди:
  9744:10502timeouts/8687presents;11544:3432/4412;24184:1910/251. GPUerrors0,
  дваagent_error/access violation. Это не результат layered fix72eb на егоПК.
  Санитизированный итог: evidence/friend-build-mismatch-20261101.json.

## Итоговая логика

Выбор PID сначала проверяет реальный read-only handle, живой процесс, модуль и
точный SHA256. Недоступные/несовместимые процессы не мешают единственному
совместимому. Два реальных совместимых процесса остаются ambiguous; первый
вслепую не выбирается. Обычный запуск без--pid продолжает ждать/переподключаться
при появлении новой игры. Явный--pid остаётся намеренно закреплённым.

Агент автоматически загружается после свежей квалификации игрового контекста,
в том числе на клиенте при выключенных эффектах. Отдельных Python/Node/FridaDLL/
VCredist нет: Frida17.18.0/agent/profile/runtime статически встроены. Нечего
докачивать при запуске. Несовместимая игра не обходится неподтверждённым профилем.

Ожидаемая потеря identity/ownership во время квалификации приостанавливает
конкретный Tick и возобновляется на свежих данных. Ошибки настоящих gameAPI/
physics вызовов не проглатываются: agent_error теперь содержит stack/thread/
generation. Host выключает воздействия и отменяет одноразовые/полётные запросы,
ожидает штатной очистки старого агента и делает новую попытку через1/2/4/8/16с.
Подтверждение очистки не обходится таймером. После30с здоровой работы backoff
сбрасывается. Старые Teleport/полет автоматически не воспроизводятся. После
истинной ошибки нужные эффекты пользователь включает заново; это требование
AGENTS.md о disarm при agent error, а не незаметное возобновление опасного запроса.

Навигация сохраняет работающие forceABI, identity/authority/focus/F9 и attitude.
Добавлен incremental collision-checked A*: несколько участков пути, возможность
сначала отлететь от цели, проверка каждого следующего сегмента, shortcut только
по свежему body sweep. Верхние границы:2048nodes,радиус70м,30sweeps/Tick, прежний
6мс native query budget. После тупика/циклического обхода начинается полный
локальный поиск; после неудачи пауза1.5с и повтор с другим разрешением200/100см.
Неизвестный query из-за исчерпанного бюджета не объявляется свободным проходом;
незавершённое ребро поиска продолжает проверяться позже. Недоступность пути —
текущий результат ограниченного поиска, не доказательство глобальной невозможности.

Слабый начальный контакт со стеной: из actual read-only reflection текущего EXE
получены Normal64/24bytes, PenetrationDepth160/float,flags173,Component216.
Сведения и exact hash: evidence/drone-hit-result-layout-20261101.json. Только
serial-qualified контакт <=75см с конечной unit normal, свободным внешним концом
и reverse sweep до того же component может дать медленную outward команду
<=1.5м/с. Телепорта/отключения collision нет. Без подтверждения контакта торможение.
Семантика: [Epic FHitResult](https://dev.epicgames.com/documentation/en-us/unreal-engine/API/Runtime/Engine/Engine/FHitResult?application_version=5.5).

Renderer72eb не переписан без новых фактов: существующие DComp/layered fallback,
50мс freshness и focus/context guards сохранены. Друг продолжал запускатьc77b;
новая поставка должна заменить его старый EXE. В launcher показаны версия/PID/
состояние соединения; runtime startup пишет embedded runtime/no-download.

## Реально выполненные проверки

Из корня репозитория:

- `node tests/drone_tests.js`: воспроизведение exit1, затем exit0/3197.
- `node tests/drone_navigation_tests.js`: dead-end reproduction exit1; после
  incremental поиска exit0. Прежние13сценариев сохранены. Дополнительные shared
  Node/native сценарии: открывшийся боковой обход, почти касание стены, цель
  рядом со стеной, дверь в здание, тупик с крышей/выход назад, закрытая комната,
  неглубокий contact->выход->продолжение. Модели имеют0коллизий, не UE acceptance.
- Read-only `SessionReader(30744)`/reflection HitResult: exit0, exact EXE SHA
  совпал; никаких инъекций/игровыхAPI/input/записей в этой проверке не было.
- `.\build.ps1 -BuildDirectory build\recovery-navigation`: первый exit0,
  16/16CTest/9.90с; послеcontact/realbridgefixture exit0,16/16/10.81с.
  Native выполняет shared scenarios в том же Frida runtime; реальные hardware
  D3D11/DComp/layered fixtures сохранены. Реальный own child пережил3load,
  fault/acknowledgedcleanup/reload/native detach/reload. Это не flight/shot game.

Финальная clean package, запуск с рабочего стола и выдача будут записаны далее.
Новый игровой полёт и отсутствие мерцания на ПК друга пока не приняты. GUI/
Computer Use/автоматического игрового ввода/самостоятельного движения не было.

## Чистая поставка и фактический запуск

Последний dirty `build/recovery-navigation` exit0/16из16/10.06с после нового
client-prewarm guard и проверки неоднозначности двух real own-child процессов.
Затем checkpoint c75b5aa0f0cde344add790ef3db50cf6e46e743f, дерево чистое.
`.\build.ps1 -BuildDirectory build\recovery-release -Package` реально exit0,
16/16CTest/10.05с. Поздние shared unknown-query/context-change checks вошли сюда.
Native checks: 11212; bridge20checks/3actual loads.

EXE0.2.9-c75b5aa0f0cd SHA256
91D930BDFEEBACF1619E9ACC4AB28E131DF0A5AF2EF660F88E9E77FD636A8A43.
`python work/package_current_portable.py --build 0.2.9-c75b5aa0f0cd` exit0,
6entries/CRC/manifest+EXE SHA совпали, ZIP36775709bytes/SHA256
6ED2DF67D02630B6EFDCC926870C27447A253951DC479D0029186551FE49709D.

Release `--probe3 --root build/recovery-automatic-probe` без--pid exit0:
automatic candidates2/qualified1/unreadable1, выбран30744, ready,28functions,
gameplayfalse. EXE из извлечённого portable скопирован в Desktop/AerisFPV;
прежние6файлов/config/существующий ярлык сохранены в ignored
work/recovery-delivery/desktop-before-c75b5aa0f0cd. Новые файлы проверены поSHA.
Проба именно установленного portable из Desktop working directory:
`Start-Process Desktop/AerisFPV/AerisFPV.exe --probe1 --no-connect --root
<repo>/build/recovery-portable-smoke -WorkingDirectory Desktop -WindowStyle Hidden
-Wait -PassThru` exit0. Никаких неявных зависимостей от CWD/папки исходников.

Создан Desktop/Aeris FPV.lnk -> Desktop/AerisFPV/AerisFPV.exe --verbose,
без старого--pid, рабочая папка Desktop/AerisFPV. Перед нормальным запуском свежий
CIM подтвердил отсутствиеAeris, доступный game30744 и недоступный9884. Запущена
единственная интерактивная копия, AerisPID30192, sourcec75b5aa0f0cd.
Snapshot18:38:31.788UTC ready/28functions/PID30744, automatic/2/1/1,
контекст вне игрового сеанса, все5воздействийfalse. Это запуск и выбор игры,
не новый полёт/попадания/игровая инъекция. Автоматическая загрузка агента ждёт
живой квалифицированный контекст; реальная3-кратная очистка/загрузка проверена
в own-child fixture, а не объявлена игровой приёмкой.

Полные результаты: evidence/recovery-navigation-release-20261101.json.
Новый полёт/устойчивость в игре и экран друга ещё требуют проверки. Журналы
друга из последнего архива относятся кc77b, его нужно заменить новой поставкой.
