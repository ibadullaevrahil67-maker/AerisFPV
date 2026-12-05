# Актуальные проверки 0.2.4

[Исправление фокуса и исследование возврата](FIXES_0.2.4.md). Чистые build/revision/CTest/startup результаты — verification пакета; прежние результаты ниже не переносятся автоматически.

# Актуальные проверки 0.2.3

Новые функции и выполненные проверки: [FEATURES_0.2.3.md](FEATURES_0.2.3.md). Exact build/revision/CTest результаты — verification пакета. Исторические результаты ниже не переносятся автоматически.

# Актуальные проверки 0.2.2

Текущие выполненные проверки, включая один выявленный провал и последующее исправление: [FIXES_0.2.2.md](FIXES_0.2.2.md). Окончательный чистый Release прогон — verification/test-results.xml и LastTest.log. Предыдущие результаты ниже относятся к прежним версиям и не переносятся автоматически.

# Актуальные проверки 0.2.1

Результаты текущего исправления по пользовательскому отзыву: [FIXES_0.2.1.md](FIXES_0.2.1.md). Старые результаты ниже относятся к0.2 и не переносятся автоматически. Финальные проверки чистой0.2.1 содержатся непосредственно в verification/ пакета.

# Выполненные проверки 0.2 — 2026-10-30

Рабочий каталог всех команд ниже: `C:\Users\levitant\Documents\Codex\2026-10-30\c-users-levitant-documents-codex-2026\outputs\Aeris-FPV`. Конфигурация C++: Windows x64 Release, VS2022/v143/SDK10.0.26100.0. Это текущий этап переноса Aeris; старые результаты отдельно в HISTORY_0.1_TEST_REPORT.md.

| Точная команда/сценарий | Exit | Фактический результат | Артефакт / предел вывода |
|---|---|---|---|
| `.\build.ps1 -BuildDirectory build\native-debug` (последний pre-checkpoint build11) | 0 | Release собран, CTest 6/6 | build/port-build11.log; build/native-debug/test-results.xml и Testing/Temporary/LastTest.log. Не доказывает gameplay |
| `.\build\native-debug\Release\FpvTests.exe` | 0 | 70 checks | В LastTest.log: units/ranges/FOV/projection/bones/stale/target/config/lifecycle; дополнительно реальные GUI bindings и hidden viewport geometry fixtures |
| `.\build\native-debug\Release\AerisFPV.exe --renderer-check build\native-debug\renderer-check` (CTest) | 0 | 5 страниц и 5 тем исходного меню; native own-window input/upload fixture; настоящий toggle и MenuMotion конечный кадр; GPU readback 1937 nontransparent pixels; 12 hidden swapchain resize/capacity циклов; D3D feature level 0xb000 | renderer-report.json + menu-*.png/theme-*.png. Это реальные hardware/own-window проверки, не изображение игры и не автоматизация чужого GUI |
| `.\build\native-debug\Release\AerisFPV.exe --probe 1 --no-connect --root build\native-debug\startup-fixture` (CTest) | 0 | connection_disabled, без игрового доступа/инъекции | startup-fixture/logs; не утверждает, что процесс игры отсутствовал |
| `.\build\native-debug\Release\AerisFPV.exe --instrumentation-check build\native-debug\instrumentation-check` (CTest) | 0 | Frida на собственном дочернем процессе: float600→1200, double0→123/456/789; detach возвращает штатное | instrumentation-report.json; подтверждает ABI стенда, не game hooks |
| `node --check agent\runtime.js` | 0 | Синтаксис прошёл | LastTest.log; отдельно синтаксис не проверяет игру |
| `node tests\agent_tests.js` | 0 | 21 проверка исполняемого настоящего runtime.js с original 03_math.js | LastTest.log. Изолированная модель памяти/native calls: Space/3D/no-input, Fly priority, mode reset/rearm/restoration, owner change, actual ApplySpread return/FOV/distance, detach. Это не game physics/server |
| `.\build\native-debug\Release\AerisFPV.exe --startup-check 2 --no-connect --root build\port-start-missing` | 0 | Обычный run_ui startup/shutdown, отсутствующий конфиг диагностирован, создан безопасный config | build/port-start-missing.txt и root/logs/runtime.jsonl. Фокус меню/взаимодействие с игрой не подтверждаются этим запуском |
| Та же команда с `--root build\port-start-corrupt`, предварительно config содержит `{broken` | 0 | Parse error записан, дефолты/закрытие сработали | build/port-start-corrupt.txt и runtime.jsonl; повреждённый конфиг не вызвал crash |
| `.\build\native-debug\Release\AerisFPV.exe --startup-check 2 --no-connect --root build\port-final-start` | 0 | Повторный запуск после обновления диагностики | build/port-final-start.txt и root/logs; game access выключен |
| `.\build\native-debug\Release\AerisFPV.exe --probe 4 --verbose --root build\port-final-live` | 0 | Настоящее read-only подключение, PID20636, state ready, qualified functions5; late camera path тоже прочитан | build/port-final-live.txt / last-check.json / logs. Никаких включённых Silent/Fly/Speed; эффекты не проверялись |
| Повторное чтение Shipping EXE SHA-256 и Steam appmanifest_2707940.acf | 0 | Хэш B9CC...F38E, Build23452483 совпали | profiles/23452483.json и build manifest идентифицируют совместимость |
| Проверка source hashes списка ORIGIN относительно исходного Aeris, затем UTF-8 чтение всех C++/JS | 0 | 34 файла/ресурса побайтно совпадают; 5 адаптированы с сохранением source и ported SHA-256 | aeris/ORIGIN.json. Исходное Git дерево отдельно повторно чистое |

Последняя read-only проба: {"valid_samples": 207, "invalid_samples": 1, "characters": 9, "acquisition_ms": 1.4462, "pid": 20636, "state": "ready"}. Первое позднее чтение открывает собственный read-only handle; последующие валидные late_camera_read_ms: [1.0147, 0.0306, 0.0258]. Это стоимость чтения cache, не измеренная сквозная задержка экрана.

## Выявленные ошибки, без ослабления проверок

Первая сборка переноса нашла пропущенную скобку в новых page bindings; следующая — Win32 macro `near`, конфликтовавший с именем локальной переменной. Исправлены исходники. Core-regression в build/port-build5.log упал после проверки65: дальний корректный capsule box имел ширину <1 px и ошибочно отбрасывался. Исправлен builder, ожидание теста «ровно 500 м включается» сохранено. Затем весь набор 6/6 прошёл. Дополнительно устранён один не-UTF8 em dash, появившийся при переносе текста; финальные исходники декодируются как UTF-8.

## Игровые наблюдения и невыполненные проверки

Пользователь проверял 0.1.0-dc2e45f5f4e3 на стороннем сервере: сообщил lag/смещение WH, слабое ускорение, отсутствие реакции Fly на Space. В сохранённом runtime Fly дважды входит и сбрасывается через110/117мс; Speed ~7.88м/с без известного постоянного input/multiplier недостаточен для вывода. Новая сборка 0.2 пользователем ещё не проверена.

В текущем этапе автор не включал новые воздействия на стороннем сервере, не выполнял controlled gameplay Fly/Speed, не подтверждал ESP на изображении игры, Silent попадания или серверное принятие. Смена PID11644→20636 наблюдалась между read-only пробами; причина перезапуска не установлена. GUI/browser automation не использовалась. Godot/headless/OpenGL Project Echo не применяются к самостоятельному UE/Direct3D проекту.

После чистого checkpoint упаковочный build.ps1 -Package повторяет весь CTest; точные результаты чистой сборки и её source revision сохраняются непосредственно в verification/ и build-manifest.json выдаваемого пакета. Если эти файлы отсутствуют, считать чистую упаковку непроверенной.

## Проверка обычного запуска с игрой и обнаруженный focus race

0.2.0-0e8e210b79b5 запущен через Start-Process, PID11832, actual game PID20636. Runtime подтвердил ready, реальные сущности, GPU presented444, camera_age_ms0.1872, entity_age_ms16.1826, device_errors0. Но menu_open_error сообщил после AttachThreadInput foreground==menu HWND и prior_active0: исходная проверка Aeris принимала game/prior_active и отвергала уже активировавшееся своё меню. Исправлена проверка только для exact menu HWND с thread ownership; все запреты чужих/неизвестных окон сохранены и добавлены три регрессии. Launcher теперь ждёт первого законченного sample, чтобы не считать ещё исследуемую игру отсутствующей. Проверка нового запуска выполняется на следующей чистой ревизии; сведения о ней лежат в delivery-verification.json, а не переносятся автоматически с этой неудачной попытки.
