# Исправление отклонённой c77b: native-навигация и вывод у друга — 2026-11-01

Пользователь отклонил c77b: дрон ждёт за препятствием, иногда сильно дёргается;
у друга одновременно мигают весь ESP и FOV. Не считать приёмкой этой версии
прежний успешный подлёт f597/c772 или проход Node-модели. Исходный Git3ce6ca5
был чистым. В начале работ Aeris23236/c77b был подключён --pid20268 --verbose;
второй недоступныйShipping9884 не использовался. Raw журналы сохранены в ignored work/.

## Установлено и воспроизведено

1. В реальном журнале этого ПК: 50статусов после старта полёта;23blocked,
   6unreachable,18direct,2braking,1безmode; budget_exhausted0. При зависании
   примерно в21м от цели планов обхода0 и всего1–2sweeps/Tick: поиск не начинался.
   В отдельном owned Python child через Frida17.18.0 исполнен реальный guidance.js:
   `now - (-Infinity) >= 120` вернулfalse; планов0, modeblocked. После конечного
   planned=now-120: сравнениеtrue/планов1/modedetour/измеренныйwaypoint.
   Это наблюдение исполнения данного движка, не утверждение об общей семантике JS.
   Бесконечный sentinel был дефектом переносимости runtime. Node не выявил его.
2. Новый native regression добавлен в существующий own-child ABI fixture. До
   исправления реальный C++/Frida тест упал native_obstacle_search_never_started,
   хотя все Node-тесты прошли. После фикса тот же тест проверяет2050assertions,
   включая собственную численную модель здания/крыши/терминала; реальные force
   pointer/FName/bool/restore ABI checks сохранены. Игровой полёт не выполнялся.
3. Angular heading раньше определялся знаком desired velocity, включая обратную
   команду торможения возле цели. Тело могло получать180-градусный разворот при
   торможении, а negative vertical acceleration меняла направление desired up.
   Теперь heading следует маршруту, ограничен наклон20градусов, угловая скорость
   до90градусов/с и изменение команды240градусов/с² по реальному dt. Мировые
   силы/компенсация гравитации не сглажены, торможение не ослаблено. В telemetry
   добавлены quaternion, angular command/target и up. Причина всех фактических
   рывков не объявляется установленной; проверены именно скачки команд.
4. Из пользовательского Aeris-logs.zip разобраны4последовательных процесса:
   c772/PID18008, c77b/PID6528,24824,12380. У6528:2796capacitytimeouts,
   855presents,0deviceerrors; у24824:277timeouts/11presents/0deviceerrors;
   у12380:211timeouts/1786presents/0deviceerrors. Есть активные2сек интервалы
   с43–44timeouts и1–2presents при нулевом приросте invalid/inactive frames.
   Код на каждом timeout явно скрывает всю поверхность, включая FOV. Это
   подтверждает конкретный путь исчезновения в его журнале. Источник задержек
   driver/DWM/конфигурации данным архивом не установлен. Поздние invalid/focus
   drops и загрузки карты отдельно не выдаются за ту же причину.
5. Начальный просроченный seed кадра раньше запрещал вызов independent late
   camera provider. Добавленный renderer fixture до фикса реально упал
   invalid_seed_skipped_current_camera_acquisition. Теперь свежий provider
   опрашивается до окончательного отказа. В нормальном пути до ожидания очереди
   строится только header; геометрия/FOV рассчитываются один раз после ожидания.
   Guards50мс/context/foreground не ослаблены.

## Вывод при повторных таймаутах

После3capacitytimeouts в2сек renderer один раз переходит с DirectComposition
swapchain на layered presenter. Direct2D/DWrite продолжают рисовать на D3D11 GPU
в offscreen texture; staging и premultiplied32-bit DIB переиспользуются до resize.
UpdateLayeredWindow передаёт готовый образ без проблемной DXGI очереди. При этом
старый DComp host/device корректно освобождается, создаётся один layered host;
нет постоянных пересозданий/циклических переключений. На здоровом основном ПК
прежний DComp path сохраняется. После device loss выбранный backend сохраняется.

После GPU readback ещё раз проверяются50мс/valid/focus/minimized. Просроченный
образ скрывается, не продлевается и не выдаётся за свежий. Точные пиксели и
проекция сохранены; рисование не заменено фальшивыми объектами. Явное скрытие
при потере фокуса/меню/невалидном контексте осталось. Метрики показывают backend,
причину/число переключений, layered submissions/readback/update cost и причины
отклонения текущего кадра. Возможен дополнительный GPU→CPU расход в fallback;
его стоимость на ПК друга ещё не измерена. Эксклюзивный fullscreen не обещается.

Связанные первичные API-источники:
- https://learn.microsoft.com/en-us/windows/win32/api/dxgi1_3/nf-dxgi1_3-idxgiswapchain2-getframelatencywaitableobject
- https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-updatelayeredwindow
- https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-setlayeredwindowattributes

Новый layered host не вызывает SetLayeredWindowAttributes перед UpdateLayeredWindow;
документированное несовместимое сочетание исключено. Эти документы не доказывают
конкретный сбой драйвера на чужом компьютере.

## Файлы

- agent/drone_guidance.js/runtime.js: finite planner clock, route heading,
  bounded attitude и соответствующая telemetry.
- scripts/embed.py, CMakeLists.txt, tests/drone_native_checks.js,
  src/instrumentation_check.cpp: тестирование guidance в native Frida runtime.
- src/esp_frame.cpp, gpu_overlay.cpp/.h, ui.cpp: lightweight header/late acquisition,
  one-way layered fallback, reusable GPU/DIB buffers, rejection diagnostics.
- tests/core_tests.cpp, tests/drone_navigation_tests.js: header без ранней
  проекции, bounded angular/tilt, сохранение heading во время торможения.

## Выполнено в этом задании

Из корня Aeris-FPV:
- `python work/reproduce-frida-guidance.py`: exit0; сначала native plans0/
  сравнениеfalse, затем после фикса plans1/detour/сравнениеtrue. Только own child,
  без доступа/вызовов/записей в игре.
- `.\build.ps1 -BuildDirectory build\native-navigation-fix`: первый reproduction
  exit1/15из16, instrumentation_native_abi FAIL/7.77с. Новые проверки не пропущены.
- Та же команда после фикса finite/attitude и нового render reproduction:
  exit1/15из16/windows_renderer FAIL/5.35с; native regression ужеPASS.
- Та же команда после late-header фикса: exit0/16из16/8.25с.
- Первый layered fixture exit1/windows_renderer FAIL/5.37с: тест использовал
  накопленный timeout предыдущего fixture. Изоляция состояния уточнена; вместо
  ручного счётчика теперь3реальных production waits на несигнальном Win32event.
- Та же команда с layered production fixture: exit0/16из16/8.30с.
  3блокированныхwaits не draw/Present, после третьего выбран fallback; совпали
  GPU pixels обоих backends и реальный DIB после UpdateLayeredWindow;12moving
  clear cycles, отсутствие старых pixels, переиспользование ресурсов, stale reject,
  resize1920x1080; HWND оставался скрытым. FullHD readback3.92мс/update3.10мс
  этого единичного прогона — не benchmark/не ПК друга.
- `node tests/drone_navigation_tests.js`: exit0/14486checks; прежние13моделей
  сохранены,0коллизий, добавлены attitude/heading checks.
- `node tests/drone_tests.js`: exit0/3192. Остальные тесты вошли в full CTest.
- `git -c core.whitespace=trailing-space,space-before-tab,cr-at-eol diff --check`:
  exit0 перед оформлением checkpoint.

Node и native модели не заменяют UE/server acceptance. Новые полёт, отсутствие
рывков и устойчивый вывод на ПК друга требуют его проверки. Новая версия пока
не упакована/не заменяла текущую c77b на момент этой записи. GUI/Computer Use,
игровой ввод и самостоятельные эксперименты движения не использовались.

Санитизированные данные друга: docs/evidence/friend-render-capacity-20261101.json.
Сырая копия архива/журналов остаётся в ignored work/friend-logs-20261101/.

## Чистая поставка и запуск

`.\build.ps1 -BuildDirectory build\native-navigation-release -Package`: exit0,
16/16CTest/8.74с, source72eb289f184294933b38656ecb3de240f57547ab.
Последующие изменения — только документация. Native2050checks, собственные
forceABI tests, DComp и layered hardware fixtures прошли в этой чистой сборке.

EXE `dist/AerisFPV-0.2.9-72eb289f1842/AerisFPV.exe`, SHA256
F5C945E592D26C68243F009CAF56BB62CED82DB7D923CE158B9114B2811108F5.
`python work/package_current_portable.py --build 0.2.9-72eb289f1842` exit0,
ZIP36749264bytes/6files/CRC/EXEhash/manifest совпали, без личныхlog/config/PDB.
Архив `dist/AerisFPV-0.2.9-72eb289f1842-portable.zip`, SHA256
6942776148AF3F6D27A24471A95DBB798450A729E67384918049CA540C031883.
Распакованный EXE `--probe1 --no-connect --root build/native-navigation-portable-smoke`
через Start-Process Hidden/Wait реально exit0. Это startup, не чужой экран.

Свежий CIM подтвердил те же доступный20268/недоступный9884 и только старыйAeris23236.
Release `--pid20268 --probe2 --root build/native-navigation-live-probe` exit0,
52valid1invalid/ready/gameplaytrue/28functions. СтарыйFlyfalse иdroneinactive,
точныеPID/path/EXEhash/privateendpoint проверены. Команда
`python work/finish_drone_update.py --pid 23236 --build 0.2.9-c77b7e89e12b`
exit0: штатный stop handshake и завершение, безkill/gameinputs/GUI.
Новый `Start-Process` release `--pid20268 --verbose` запустил AerisPID32036,
единственную interactiveкопию. Snapshot17:51:22.089UTC ready/reasonempty/
gameplaytrue/28functions; silent/fly/speed/god/ammo false. Игра не закрывалась.

Кандидат установлен, но новый полёт/отсутствие физических рывков и экран друга
ещё не приняты пользователем. Переход на layered при настоящем driver/DWM
таймауте на его ПК требует проверки; hardware/readback тест на этом ПК этого
не заменяет. Оригинальные c772/c77b EXE и архивы сохранены.

Запуск/пакет/пределы: docs/evidence/native-guidance-render-release-20261101.json.
