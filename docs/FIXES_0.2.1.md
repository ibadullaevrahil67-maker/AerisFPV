# Исправления по игровому отзыву — 0.2.1, 2026-10-31

Проблемная пользовательская версия: **0.2.0-5fb2999ad4f3**. Пользователь сообщил: ESP/FOV в главном меню, исчезновение FOV в матче, дубли ползунков/lag palette, ожидание вкладок, голубые союзники при выключенном Show Allies, радужная дистанция и разная фаза RGB, уход рамок вверх/движение при повороте камеры. Фото пользователя подтверждает плавающие над сценой метки; оно не считается новой проверкой исправленной версии.

## Причины и изменения

| Проблема | Подтверждённая причина | Изменение 0.2.1 |
|---|---|---|
| Рамки уходят от сцены | В игре LocalPlayer.AxisConstraint=0, MaintainYFOV. Предыдущий проектор всегда рассчитывал FOV по ширине окна. Runtime FOV≈80°, исходный Aspect≈1.333, viewport2560×1440; disassembly конкретного EXE подтверждает Y-конверсию через исходный Aspect | projection_focal_pixels повторяет реальную X/Y/major-axis/letterbox/legacy ветку. И ESP, и кольцо используют один масштаб. Учитывается optional camera override и offcenter. Недостоверные параметры блокируют данные. Никакого произвольного сдвига вниз |
| ESP/FOV работают в main menu | Наличие валидной камеры ошибочно считалось gameplay admission | Как в Aeris, требуется квалифицированный сеанс/локальный живой владелец. FPV adapter проверяет FPVGameState begunPlay, игровой controller, локальную команду; renderer и command bridge проверяют owner freshness. В FrontendMap контроль не проходит |
| Вкладки появляются через секунды | pointer_down менял Menu.page(), но прежний Host следил только за view_revision. Перерисовку случайно запускал секундный статус | Производственный MenuCanvas.input проверяет и смену page, сразу запрашивает redraw. Все пять исходных страниц с hit regions подготовлены заранее; переключения используют cached image. Изменение settings/geometry инвалидирует соответствующий cache |
| Дубли/следы ползунков | Полный bitmap transition запускался заново во время drag; сохранённый pixels уже описывал цель, а видимый кадр ещё старую фазу. Патчи/RGB не вносились в канонический bitmap | Один актуальный bitmap; исходные Aeris row/palette patches + MenuMotion::paste, без полного перехода во время правок/навигации. Release тоже перерисовывается. RGB preview обновляет тот же bitmap |
| Палитра тормозит | Full render и синхронный Config.save при каждом mouse move | Реальный исходный render_active_slider_patch с cached color background; config persistence вынесен в собственный worker с coalescing/debounce250мс, flush при завершении. Поток ввода не ждёт запись файла |
| Ползунки Movement неверны | Patch вызвал compact layout из Silent/старого Drone page, full Movement использовал обычный layout | Аргумент compact теперь соответствует реальной странице. Ошибка сначала воспроизведена byte-comparison регрессией, исправлен код, ожидание не ослаблялось |
| Голубые «союзники» | Team неизвестна — старый builder всё равно рисовал unknown cyan, обходя ally filter | Перенесено правило display_eligible Aeris: неизвестная принадлежность не считается hostile и не рисуется; известные allies фильтруются отдельно |
| Радужная Distance | Builder использовал boxColor для RenderText | Взята константа label оригинального Aeris: (.92,.96,.98,1), независимо от RGB |
| Разная фаза RGB | Цвет вычислялся по отдельному чтению времени для каждой роли/персонажа | Один cycle на весь RenderFrame; ally/enemy box/skeleton используют его при включённых соответствующих RGB toggles |
| Рваный pose/root | Проверялся pose selector/frame, но не стабильность ComponentToWorld за время чтения bones | Дополнительная проверка неизменности mesh transform; torn pose отклоняется, не заменяется выдуманной геометрией |

Карта точных данных/инструкций и команда воспроизведения: `profiles/evidence/23452483-projection.md`. Дополнительные исходные gameplay_session.h/render_frame.cpp/snapshot_pipeline.cpp Aeris сохранены с provenance для review; Arma структуры не компилируются в FPV. Исправления FPV используют реальные игровые данные, а не Arma offsets.

## Выполненные проверки

Рабочий каталог: `C:\Users\levitant\Documents\Codex\2026-10-30\c-users-levitant-documents-codex-2026\outputs\Aeris-FPV`.

- `.\build.ps1 -BuildDirectory build\feedback-fixes` — последняя pre-checkpoint команда, exit0. Полный Windows x64 Release/CTest **6/6**. `build/feedback-final-check.log`, `build/feedback-fixes/test-results.xml`, LastTest.log.
- `.\build\feedback-fixes\Release\FpvTests.exe` — exit0, **82 checks**: прежние + допуск main-menu с валидной camera, живой owner, unknown/ally filtering, фиксированный white label, единый RGB phase, фактические ветки projection scaling и viewport. Это кодовые проверки, не изображение игры.
- Windows renderer fixture: реальные original menu/own-window input/GPU readback/resize; дополнительно **57** последовательных состояний slider/palette, побайтно равных отдельному полному render, и **15** мгновенно scheduled cached tab switches. Последние timings: {"cached_tab_switches": 15, "max_cached_tab_ms": 2.9314, "max_comparison_full_render_ms": 65.2903, "max_patch_ms": 20.1039, "pixel_identical_slider_palette_states": 57}. Миллисекунды относятся к подготовке bitmap на тестовом компьютере под текущей нагрузкой, а не к полной задержке до дисплея. Системная задержка не обещается нулевой.
- Native Frida ABI own-child и 21 actual JS control-flow checks остались в полном наборе. Воздействующие функции в этих игровых read-only пробах не включались.
- `.\build\feedback-fixes\Release\AerisFPV.exe --probe 4 --verbose --root build\feedback-final-live` — exit0, PID20636, ready, **211 valid/1 invalid**, gamePlay true, real entities9, functions5, projectionAxis0/aspect1.3331548. Last acquisition2.1546мс. `build/feedback-final-live/last-check.json`.
- `python scripts\inspect_projection.py --pid 20636` — exit0, точный хэш совпал, current axis0/legacy0/override0. `build/projection-audit.json`. Только чтение; не вызывает методов игры.
- Последующая `.\build\feedback-fixes\Release\AerisFPV.exe --probe 2 --verbose --root build\feedback-context-now` — exit0, действительный world **FrontendMap**, controller **BP_FrontendPlayerController_C**, pawn null, GameStateBase; camera валидна, но **gameplay=false**, team=-1, entities0. Это реальное наблюдение отказа допуска main menu; само отсутствие изображения кольца ещё должен подтвердить пользователь. Не записывает в игру.

Были реальные неуспешные прогоны: первый старый fixture не содержал session fields и после добавления admission корректно перестал рисовать; сценарий исправлен явным валидным контекстом, отдельный menu-negative-test сохранён. `feedback-sliders.log` воспроизвёл несовпадение Movement patch, код исправлен. `feedback-fourth.log` получил ошибку existing hidden-window fixture: physical cursor сместился на1px во время проверки inactive window при запущенной пользовательской игре; проверки не менялись, последующие полные прогоны прошли. Старые renderer-error/report теперь удаляются в начале конкретного fixture, чтобы не смешивать артефакты разных запусков.

## Не подтверждено

Новая сборка пользователем ещё не проверена: исчезновение показанного смещения, стабильность во время движений камеры/анимации, переключение меню в матче/main menu и отсутствие пропадания FOV требуют проверки **конкретного нового EXE**. Меню/математический test не подтверждают попадания Silent Aim либо Fly/Speed на сервере. Движение и projectile Rage в этом исправлении не объявлены завершёнными.

## Короткий повторный тест пользователя

1. Начать в main menu: приложение и его меню доступны, игровых ESP/FOV нет. Войти живым солдатом в матч: закрыть меню, FOV должен появиться при включённом «Фов».
2. Несколько раз переключить страницы; перетащить FOV/дистанцию/Fly speed/multiplier и SV/hue palette. Следов нескольких ручек/полос быть не должно; вкладка не ждёт секундного статуса.
3. Show Allies off: известные allies и unknown отсутствуют. RGB on для обоих лагерей: одинаковая фаза; расстояния всегда белые.
4. У неподвижной цели поворачивать/наклонять камеру, затем пройти вбок и приблизиться. Проверить root/кости/рамку. Сохранить короткую запись с build id, `config.json`, `diagnostic-report.json`, `runtime.jsonl` (лучше запуск с --verbose), viewport/DPI. Отдельно отметить, совпали ли имя карты/режим, оружие/ADS/состояние камеры.

Чистая выдаваемая ревизия/EXE hash — build-manifest.json; результаты повторного чистого package build — verification/. Исходное дерево Aeris повторно проверено чистым и не изменялось. GUI/browser automation не применялась.
