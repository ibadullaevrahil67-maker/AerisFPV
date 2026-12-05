# Стабильность и навигация Aeris-FPV — 2026-11-01

Объект работы — самостоятельный Aeris-FPV, не исходный Aeris/Arma 3. Пользователь
уточнил ошибку в промпте. Hunter/Follow отсутствуют в этой ветке и не добавлялись.
Начальное дерево чистое, HEAD 33474a2. Работающая c772/PID33096 с --pid31952
не закрывалась и не заменялась; второй Shipping9884 не квалифицирован как игра.

## Что установлено в исходниках и воспроизведено

1. Исключение callback меню выходило за Win32 boundary. Новый hidden-HWND fixture
   до исправления реально упал с `A menu callback exception escaped the Win32 callback boundary`.
   Необработанные исключения acquisition/effects jthread также могли завершить процесс
   через std::terminate; исключения UI tick завершали run_ui. Это пути отказа кода,
   не установленная причина конкретного завершения на компьютере друга.
2. Native Frida callbacks напрямую меняли JSON/состояние Bridge. Теперь callbacks
   имеют собственную shared lifetime и только кладут факты в ограниченную очередь;
   effects owner применяет их. Поздние события старой generation изолированы.
   Тест проверяет callback из другого потока, malformed JSON, потерю heartbeat,
   отмену не подтверждённого TP и позднее событие после retirement. Гонка на ПК
   друга не воспроизводилась и не объявляется доказанной причиной его симптомов.
3. Потеря агента раньше скрывалась close() как inactive: старое намерение могло
   инициировать новое подключение. Теперь detach/error/heartbeat timeout передаются
   как ошибка, воздействия разоружаются, TP/drone requests отменяются. Shutdown
   по-прежнему ждёт штатное safe_to_detach; принудительный detach ради таймаута
   не добавлялся. Независимые UI/reader/renderer не закрываются из-за ошибки агента.
4. Дистанция до препятствия в плане дрона удерживалась до80мс, даже после появления
   нового препятствия. Actual-agent fixture до исправления реально падал на проверке
   торможения следующего Tick. Нужная длина торможения не проверялась по фактическому
   направлению инерции. Локальный веер не хранил проверенную промежуточную точку.
5. Полная заданная скорость сохранялась до пересечения цели. В терминальной
   численной модели старого пути (с исходным ограничением safeSpeed, без препятствий)
   это вызвало11пересечений цели за10с. Это не игровой flight trace.

## Изменения

- `src/component_guard.h`, `src/main.cpp`, `src/ui.h`: локальные exception boundaries,
  диагностика компонента, разоружение при неопределённом control path. Ошибка
  snapshot diagnostics не останавливает acquisition; обычные временные ошибки чтения
  обрабатывает прежний Adapter. Сбой самого worker помечается и не скрывается retry loop.
- `src/bridge.cpp/.h`: очередь callbacks с лимитом1024, защита lifetime, separate
  callback generation, heartbeat3с, причина detach, отсутствие автоматического replay.
  Внутренний агент независимо ограничивает свежесть команд150мс для дрона.
- `src/ui.cpp`, `aeris/native/src/menu_window.cpp/.h`: callback fault возвращается
  владельцу UI; ошибочное меню закрывается с освобождением capture/cursor, без
  ожидания зависшего held-input. При штатном закрытии ожидание release сохранено.
  Cursor additions своей очереди убираются до input handoff; только после проверенного
  foreground игре ставится штатный WM_SETCURSOR. Реальный курсор на ПК друга ещё
  требует проверки. Свернутое/нулевое окно не вызывает бесконечных redraw ошибок.
- `src/graphics_failure.h`, `src/gpu_overlay.cpp/.h`: HRESULT в причине ошибки,
  ограниченный GPU recovery (3сбоя, бюджет восстанавливается после30с здорового
  вывода), menu device-reset rebuild из сохранённых CPU pixels. Неисправимый сбой
  помечается как остановка соответствующего модуля; нет бесконечного пересоздания.
  Добавлены причины скрытия/freshness/focus, счётчики draw/device recovery,
  feature level/vendor/device IDs и viewport. Stale50мс guard не ослаблен.
- `src/core.cpp`: отсутствующий/неабсолютный LOCALAPPDATA больше не превращается
  в неявный относительный каталог; явный --root работает независимо от него.
  Ошибка filesystem при проверке config возвращает warning/defaults.
- `agent/drone_guidance.js`, `agent/runtime.js`: проверка fresh swept body AABB каждый
  Tick по направлению инерции и команды, три прогнозных сегмента поворота,
  bounded two-leg waypoint search и удержание обхода, hysteresis торможения,
  остановка при отсутствии прогресса4с. Лимит30queries/Tick и6мс между native
  queries: превышение бюджета трактуется консервативно как неизвестная/закрытая
  геометрия и отражается в telemetry. Отдельный native query прервать нельзя;
  реальная стоимость UE queries пока не измерена на ПК друга.
- Финальный участок использует relative position/velocity feedback и тормозную
  кривую вместо повторных пролётов на полной скорости. Координаты цели — прежний
  свежий world-space RootComponent; дополнительно проверен его owner. Ошибочные
  реальные координаты цели не установлены. Waypoint не подменяет target position.
- Native AddForce scope/identity/ABI, физические коллизии/урон/SmoothSync и другие
  принятые функции не переписаны. F9/Stop и новый Start работают без перезапуска;
  потеря focus/menu/data сбрасывает старый план. Тесты проверяют F9 после отпускания
  и новый явный запрос. Это локальное планирование, не гарантия маршрута через
  произвольный лабиринт или мгновенное торможение перед внезапной стеной.

## Реально выполненные команды (из корня репозитория)

- `.\build.ps1 -BuildDirectory build\stability` на исходной версии: exit0,
  12/12CTest,6.29с, включая Windows/D3D11 и native ABI.
- `node work/reproduce-cached-clearance.cjs`: exit1 на новом регрессионном assert
  после прежних3187checks. Сценарий перенесён в tracked tests/drone_tests.js.
- `.\build.ps1 -BuildDirectory build\stability` после добавления reproductions,
  до фикса: exit1, windows_renderer и drone_guidance FAILED, остальные не пропущены,
  CTest2.80с. Runtime/menu/tests не ослаблялись для получения pass.
- Та же команда после основной правки: exit0,14/14CTest,6.76с.
- Та же команда после расширения lifecycle/renderer tests: exit0,15/15CTest,6.86с.
- `node tests/agent_tests.js`: exit0/151; `node tests/survival_tests.js`: exit0/31;
  `node tests/drone_tests.js`: exit0/3192.
- `node tests/drone_navigation_tests.js`: exit0/14125assertions,13численных прогонов.
  Open30/60/120Hz, moving/turning target, climb, building, roof from above,
  narrow corridor, terminal obstacle,40м/с obstacle30/60/120Hz;0body collisions
  в этих моделях. Отдельно sealed-cage/unreachable, инерция при смене направления,
  stale waypoint и nonfinite input. Это не UE/сервер/клиент друга.
- `node scripts/compare_drone_terminal.js 33474a2 build/terminal-comparison.json`:
  exit0. При20м/20м/с/60Hz старый/новый: первый вход в1м1.52/2.03с; устойчивое
  нахождение в1м9.17/2.03с;11/0пересечений; maxпосле первого подхода7.59/0.97м.
  Первый контакт не ускорен; устранено повторное долгое исправление перелётов.
- `python tests/startup_environment_tests.py build/stability/Release/AerisFPV.exe build/stability/environment-manual`: exit0/3checks; явный --root при отсутствующем LOCALAPPDATA работает, без --root чистый exit1, --help exit0.
- `dumpbin /dependents dist/AerisFPV-0.2.9-c772acecffe9/AerisFPV.exe`: exit0,
  21системнаяDLL. /MT в CMake, Frida static, Python/Node не нужны обычному запуску.
- `git -c core.whitespace=trailing-space,space-before-tab,cr-at-eol diff --check`:
  exit0. CRLF скопированного Aeris сохранён согласно .gitattributes.

Renderer реально создал hidden D3D11/DComp resources и выполнил GPU readback:
прежние63pixel states/7pages/21cached tabs,12moving-clear и12capacity/resizecycles,
timeout hiding,6injected invalid/focus/minimize/late/stale cases, injected menu
callback failure и injected device-reset с настоящим пересозданием/проверкой pixels.
Это не имитация переключения fullscreen в настоящей игре. Component15checks и
Bridge7checks изолированы; native ABI использовал собственный child process.

Godot/OpenGL Project Echo не относятся к этому Windows/D3D11 проекту.
GUI/Computer Use, игровые вводы, эксперименты движения и замена запущенного
Aeris не выполнялись. Игра и старая принятая поставка сохранены.

## Что остаётся проверить

Причина смещения/мерцания именно у друга остаётся неизвестной без его журналов.
Изоляция exceptions не исключает SEH/драйверный/SDK/внешний crash. Нет доказательства
зависимости от конкретного компьютера; hardcoded пользовательских путей в runtime
не найдено, но весь спектр драйверов/режимов fullscreen/Windows не проверялся.
Нужны diagnostic-report.json, runtime.jsonl/.1, при наличии crash.txt/dmp, время
симптома, режим экрана, DPI/Hz/разрешение/модельGPU и его игровая приёмка полёта.

Точная статистика и численные прогоны: docs/evidence/stability-navigation-20261101.json.
## Готовая поставка и окончательные проверки

`.\build.ps1 -BuildDirectory build\stability-release -Package`: exit0,
16/16CTest,7.75с, чистый source `c77b7e89e12b65edb153ffa1f6e7bac8319834d7`.
Windows/D3D11, native ABI, новые component/bridge/environment/navigation checks
действительно выполнены в этой сборке. Последующие изменения — только отчёт.

Release EXE: `dist/AerisFPV-0.2.9-c77b7e89e12b/AerisFPV.exe`.
SHA256 E798306026D662795BA4049CE903BB571F5A5B86FD5EA6FFB2779355D1E3741F.
`dumpbin /dependents` для этого нового EXE: exit0,21системнаяDLL, VC Runtime DLL
нет в прямых зависимостях. Внутренние библиотеки /MT/static; дополнительные
Python/Node/FridaDLL не требуются для обычного запуска.

`python work/package_current_portable.py --build 0.2.9-c77b7e89e12b`: exit0,
6файлов, CRC/entrylist/архивный EXE SHA совпали; ZIP36740942bytes.
`dist/AerisFPV-0.2.9-c77b7e89e12b-portable.zip`, SHA256
1D395526D97E5A13EBDB91BCB9469B04FC0F71B764897B85EB8202102808C852.
Внутри только EXE/manifest/START_HERE_RU/3license-notice files, без config/log/PDB.
Убраны устаревшие номер/хеш887 из инструкции, точная версия читается из manifest.

Распакованный `build\esp-portable-smoke\AerisFPV\AerisFPV.exe --probe 1 --no-connect --root build/stability-portable-smoke-state`
реально запущен через `Start-Process -WindowStyle Hidden -PassThru -Wait` с
отдельными stdout/stderr. Exit0, last-check.json: probe_onlytrue,
stateconnection_disabled/pid0/0valid7invalid. Эти expected no-connect samples
не объявляются ошибками игрового подключения или игровой приёмкой.

Оригинальные EXE/ZIPc772 повторно проверены SHA256, не изменены.
При финальном CIM обнаружено отсутствие прежнего Aeris и новый game20268;
пользователь подтвердил, что сам закрыл Aeris. Это не новый crash и не
свидетельство самопроизвольного завершения. Нового interactive Aeris нет;
новая версия к игре не подключалась,20268 не выбирался автоматически.

Для проверки на другом ПК: распаковать ZIP в отдельную папку, запускать одну
копию; новые полёт/крыша/быстрый терминальный участок/курсоры/fullscreen/мерцание
ещё требуют пользовательской приёмки. Для анализа его симптома нужны именно
его diagnostic-report.json и журналы. Универсальное исправление ВХ не заявляется.
