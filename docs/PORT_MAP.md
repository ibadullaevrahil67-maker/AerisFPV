# Фактический перенос Aeris в 0.2

Источник: предоставленный Aeris, Git `dce7b35336bc53229a210cf11d906d6cd3319da2`. Оригинал только читается. Исходные SHA-256 записаны в `aeris/ORIGIN.json`; изменения портированных файлов находятся в Git нового проекта.

| Компонент | Исходный файл → назначение | Arma-зависимость | Что реально сделано |
|---|---|---|---|
| Меню, widgets, hit regions | native/src/menu.cpp, menu.h, esp_menu.inc → aeris/native/src | Список страниц/ключи | Скопированы; заменены только привязки страниц к FPV, добавлены движение/настройки/короткий статус; геометрия, цвета, шрифты, widgets исходные |
| Собственное окно ввода | menu_window.cpp/.h → aeris/native/src | Не зависит от игры | Скопирован и используется приложением; исправлена подтверждённая startup гонка foreground после AttachThreadInput. Добавлены три проверки, прежние сохранены |
| Анимации | menu_motion.h → aeris/native/src | Нет | Скопирован без изменений; используется между cached menu renders |
| Темы, бренд, русский язык | theme.h, brand.h, localization.cpp/.h и 17 PNG assets | Нет | Скопированы; добавлены переводы FPV-пунктов. Настройки оформления/RGB взяты из предоставленного пользовательского конфига, исходник не изменён |
| Цвета, RGB | shared/color_picker.h, esp_palette.h, rgb_cycle.h | Нет | Скопированы, вызываются меню и реальным ESP |
| GPU overlay | native/external/renderer/overlay.cpp → src/gpu_overlay.cpp | Типы RenderFrame/проверки Arma | Скопирован hardware D3D11/D2D/DWrite/DirectComposition backend и управление ресурсами; admission/late camera связаны с FPV. Убран скрытый предел радиуса FOV исходного renderer |
| Проекция/метрики | native/runtime/target_metrics.cpp → aeris/native/runtime | Требует явного базиса камеры | Скопирован без изменений, компилируется. Проекция реально вызывается core.project с UE-базисом и viewport |
| Математика Silent Aim | agent/03_math.js → aeris/agent | Методы чтения float и Echo runtime в неиспользуемых функциях | Скопирован без изменений, встроен в агент; angleDegrees используется на конкретном ApplySpread, Arma-read/scene helpers не вызываются |
| Порядок выбора целей | external/features/targeting.cpp → aeris/native/external/features | Arma EntityState и старый pixel FOV | Исходник сохранён для review. Порядок score → angular/screen error → distance → stable ID адаптирован к настоящим FPV костям, здоровью и полному угловому FOV; Arma типы не компилируются |
| Silent/Rage projectiles | external/features/projectile_redirect.cpp → aeris/native/external/features | Реальные снаряды Arma, owner tickets, скорость/баллистика/lifetime | Исходник сохранён для сопоставления, не скомпилирован в FPV. У установленного AK-12 найден hitscan-путь ApplySpread → trace → server damage; ускорять физический снаряд на этом пути нечего. Поддержка иного реального projectile path неизвестна |
| EXE/DLL lifecycle, Arma provider | external/game, fullscreen, main/controller | Arma offsets/RTTI, inject bridge | Не перенесены. Новый EXE/версионный UE адаптер и минимальные hooks соответствуют установленной игре; AerisFullscreen.dll не нужна выбранному внешнему GPU backend |

Сохранённые reference-файлы не являются реализацией соответствующей функции FPV. Адреса, кости и структуры Arma не используются адаптером FPV. Новые файлы `src/aeris_menu.cpp` связывают исходный UI с настоящим Config, не симулируют игровые функции. `src/esp_frame.cpp` формирует primitives по реальным костям/капсуле: анатомические связи, позовые границы с fallback на капсулу, центрированная outlined подпись и палитра Aeris. Доступных персонажей не ограничивает скрытый лимит количества.
