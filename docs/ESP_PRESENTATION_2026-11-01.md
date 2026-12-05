# ESP при поворотах камеры — 2026-11-01

На двух фото друга подписи расходятся при вращении, после остановки сходятся.
Ответ про отключение имён/дистанции не установил, остаётся ли одна игровая подпись.
Поэтому конкретная причина на его ПК пока не объявляется найденной. Автопилот
пользователь уже принял: «Летит и подлетает к цели» наf5975301c71b. Это приёмка
подлёта в проверенном матче, не всех лабиринтов/контакта/урона.

## Изменения

- `GpuOverlay::present` при таймауте capacity20мс просто возвращался, оставляя
  старую поверхность с координатами прежней камеры. Теперь путь явно скрывает
  поверхность и пишет причину. Новый свежий кадр возвращает её обычным путём.
  Возраст камеры/снимка дополнительно проверяется после draw перед Present.
  При нормальной очереди без таймаутов симптом друга этим ещё не объяснён.
- Два EXE из разных папок могли независимо создать два оверлея и писать один лог.
  Теперь interactive startup удерживает session-local mutex независимо от пути
  и версии. Старые версии без mutex проверяются по launcher/PID/image basename.
  Новая копия завершает свой запуск, не закрывая старую. Probe/renderer/native
  fixtures изолированы. Каждая строка лога содержит application_pid.
- Diagnostic report получает own-swapchain submitted/displayed IDs, HRESULT frame
  statistics, DWM refresh/pending, таймауты и hide reasons. Это явно НЕ измерение
  game display latency. Добавлен счётчик групп живых солдат с повторяющимся
  PlayerState; акторы не фильтруются по одному нику. Проекция/FOV не менялись.

## Выполненные проверки

Из корня Aeris-FPV:

- `.\build.ps1 -BuildDirectory build\esp-timing` exit0/12из12CTest/6.12с до
  последнего расширения diagnostics и post-draw freshness.
- `FpvInstanceTests` реально запускает native child:7проверок захвата, отказа
  второй копии, освобождения токена после выхода и отсутствия чужого release.
- Windows/D3D11 renderer провёл12циклов движущегося примитива через Present/flip
  и GPU readback: прежние позиции полностью прозрачны. Несигнальный Win32event
  воспроизвёл timeout в production present path: скрытие вызвано, новый draw/Present
  не выполнялся, собственное окно осталось скрытым. Это не чужой игровой экран.
- Старые63pixel-identical menu states,7вкладок/21cached switches/4autopilot input
  checks, unicode/cache/above-anchor и own-child force ABI сохранены.
- `Start-Process -FilePath build\esp-timing\Release\AerisFPV.exe -ArgumentList @('--startup-check','1','--no-connect','--root','build\duplicate-interactive-smoke') -WorkingDirectory <repo> -WindowStyle Hidden -PassThru -Wait -RedirectStandardError build\duplicate-interactive-stderr.txt`
  exit0: новая копия отказалась запускаться поверх старойf597/Aeris28920,
  stderr «An older Aeris is already running (PID28920)». CIM подтвердил только
  старый процесс. Игра/фокус/ввод/GUI automation не использовались.

Финальные clean package, подключение и проверка на ПК друга ещё впереди. Если
рассогласование останется при одном процессе без capacity timeouts, нужен его
diagnostic-report.json и наблюдение направления/размера смещения. Скрытие
просроченной поверхности не является доказанным универсальным latency fix.

Справка: [DXGI waitable object](https://learn.microsoft.com/en-us/windows/win32/api/dxgi1_3/nf-dxgi1_3-idxgiswapchain2-getframelatencywaitableobject),
[flip presentation](https://learn.microsoft.com/en-us/windows/win32/direct3ddxgi/for-best-performance--use-dxgi-flip-model).
Эти документы описывают API, а не причину на ПК друга.

## Доставленная сборка

`.\build.ps1 -BuildDirectory build\esp-timing -Package` exit0/12из12CTest/5.27с,
sourcec772acecffe931203d82dd397ad4248da96a726b, EXE
873AD182293043A3C29ABEC08E9467A0125CB6AAF424F2D2951FFA5CDD38AB81.
Core103/adapter66/session56/focus21/instance7/agent151/survival31/drone3187,
Windows/D3D11 renderer со всеми новыми moving-clear/timeout cases, nativeABI/startup.

`python work/package_current_portable.py --build 0.2.9-c772acecffe9` exit0:
ZIP36719965bytes/SHA A150BFC4CEC51BB2DB42C83A05C06904E919692794094C6618315C13985513EA,
6файлов, CRC/entrylist/EXEhash совпали. Нетconfig/logs/PDB/private dumps.
Извлечённый `build\esp-portable-smoke\AerisFPV\AerisFPV.exe --probe 1 --no-connect --root build\esp-portable-smoke\state`
реально запущен Start-Process Hidden/Wait, exit0. Release EXE `--pid27556 --probe3
--root build\esp-release-probe` exit0/137valid1invalid/28functions, но тогда frontend:
gameplayfalse. Это не игровая приёмка ESP.

`python work/finish_drone_update.py --pid28920 --build0.2.9-f5975301c71b` exit0,
точные PID/image/privateendpoint/freshsnapshot и Flyintentfalse проверены, старый
Aeris штатно завершён, productionstop handshake не обойдён. Запущенc772 --pid27556
--verbose, AerisPID200, единственный Aeris поCIM. На14:48:13UTC state ready/28functions,
gameplayfalse/controlled_soldier_unavailable,0errors сstartup. Rendererpresented0,
потому что вне игрового сеанса; это не доказательство realgame renderer acceptance.

ZIP передан ссылкой пользователю; запрошена проверка другом. На момент записи
ответа ещё нет. Санитизированная поставка: docs/evidence/drone-esp-delivery-20261101.json.
После release меняются только документы, функциональный EXE остаётся c772.
