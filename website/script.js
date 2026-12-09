document.documentElement.classList.add("js");

const copy = {
  ru: {
    "meta.title": "C_OS — своя система, свой взгляд",
    "meta.description": "C_OS — экспериментальная bare-metal операционная система для x86: собственное ядро, рабочий стол и встроенные приложения.",
    "nav.experience": "Оболочка",
    "nav.principles": "Принципы",
    "nav.architecture": "Архитектура",
    "nav.builds": "Сборки",
    "nav.label": "Основная навигация",
    "brand.home": "C_OS — наверх",
    "hero.statsLabel": "Ключевые характеристики",
    "hero.eyebrow": "Открытый эксперимент с ОС",
    "hero.titleA": "От первой инструкции",
    "hero.titleB": "до своего рабочего стола.",
    "hero.lede": "C_OS — операционная система, которая собирает весь путь сама: загрузка, ядро, интерфейс и приложения. Не очередная тема поверх привычной ОС, а способ увидеть компьютер на другом уровне.",
    "hero.explore": "Посмотреть на оболочку",
    "hero.source": "Исходный код",
    "hero.footnote": "Создана, чтобы исследовать. Запускайте сначала в эмуляторе.",
    "hero.stat1": "архитектуры",
    "hero.stat2": "свой рабочий стол",
    "hero.stat3": "пространство для идей",
    "preview.label": "C_OS · ОСНОВНОЙ РАБОЧИЙ СТОЛ",
    "preview.demoLabel": "Предпросмотр оболочки C_OS: обои, ярлыки и нижняя панель",
    "preview.shortcutsLabel": "Ярлыки рабочего стола",
    "preview.taskbarLabel": "Панель задач C_OS",
    "preview.start": "Открыть меню приложений",
    "preview.search": "Поиск",
    "preview.browser": "Браузер",
    "preview.files": "Файлы",
    "preview.editor": "Редактор",
    "preview.apps": "Приложения",
    "preview.appCenter": "Центр приложений",
    "preview.music": "Музыка",
    "preview.terminal": "Терминал",
    "preview.monitor": "Система",
    "preview.settings": "Настройки",
    "preview.openSettings": "Открыть настройки",
    "preview.settingsWindow": "Настройки",
    "preview.settingsTitle": "Настройки C_OS",
    "preview.closeWindow": "Закрыть окно",
    "preview.appearanceTab": "Внешний вид",
    "preview.aboutTab": "О системе",
    "preview.settingsTabs": "Раздел настроек",
    "preview.darkMode": "Тёмная тема",
    "preview.darkOn": "Включена",
    "preview.darkOff": "Выключена",
    "preview.toggleTheme": "Переключить тему оформления",
    "preview.accentLabel": "Цвет системы",
    "preview.wallpaperLabel": "Обои",
    "preview.languageLabel": "Язык оболочки",
    "preview.wallpapers": "Обои рабочего стола",
    "preview.menuLabel": "Меню приложений C_OS",
    "preview.menuSearch": "Поиск приложений и настроек",
    "preview.pinned": "Закреплено",
    "preview.allApps": "Все приложения",
    "preview.recommended": "Рекомендуем",
    "preview.showcase": "Витрина C_OS",
    "preview.getStarted": "Начало работы",
    "preview.personalize": "Оформление",
    "preview.welcomeFile": "welcome.txt",
    "preview.recent": "Недавнее",
    "preview.user": "Пользователь",
    "preview.session": "Сеанс C_OS",
    "preview.caption": "Обои, ярлыки и нижняя панель в макете повторяют рабочий стол C_OS.",
    "manifesto.index": "ИДЕЯ",
    "manifesto.eyebrow": "Всё начинается с малого",
    "manifesto.line1": "Не имитация.",
    "manifesto.line2": "Настоящий путь",
    "manifesto.line3": "от загрузчика к интерфейсу.",
    "manifesto.copy": "C_OS исследует, что происходит между нажатием кнопки питания и появлением рабочего стола. Здесь каждый слой — часть проекта, а не чёрный ящик.",
    "features.eyebrow": "Сделано в C_OS",
    "features.title": "Своя система.<br><em>Свои детали.</em>",
    "features.lede": "Технологии здесь не спрятаны за витриной — они и есть часть впечатления.",
    "features.bareTitle": "С нуля — не по шаблону",
    "features.bareCopy": "GRUB передаёт управление собственному ядру, а C_OS строит интерфейс на framebuffer — от первых строк загрузки до окон.",
    "features.archTitle": "Две архитектуры",
    "features.archCopy": "Отдельные сборки i386 и x86_64. Один проект, два способа войти в железо.",
    "features.shellTitle": "Рабочее пространство",
    "features.shellCopy": "Окна, поиск, быстрые настройки, темы и встроенные приложения — интерфейс задуман как цельная система.",
    "features.tagApps": "Приложения",
    "features.tagThemes": "Темы",
    "features.tagWindows": "Окна",
    "wallpaper.index": "НАСТРОЕНИЕ",
    "wallpaper.eyebrow": "Настроено под тебя",
    "wallpaper.title": "Рабочий стол,<br><em>который дышит.</em>",
    "wallpaper.copy": "Сливовый фон, розовый неон и циановые акценты задают новый характер C_OS. Пять обоев и светлая или тёмная тема — без лишнего шума.",
    "wallpaper.cycle": "Показать другую палитру",
    "wallpaper.alt": "Обои C_OS Nightpaws: оригинальный лис-маскот в тёмном худи на сливовом фоне с розовыми и циановыми акцентами",
    "wallpaper.prismAlt": "Обои C_OS Prism: тёмный плавный градиент от сливового к синему",
    "wallpaper.pinkAlt": "Обои Pink Orbit: тёмный розово-фиолетовый градиент",
    "wallpaper.violetAlt": "Обои Violet Lift: тёмный фиолетово-синий градиент",
    "wallpaper.orbitAlt": "Оригинальные обои C_OS Orbit: светящаяся орбитальная лента на фоне ночного индиго",
    "wallpaper.nightpawsAlt": "Обои C_OS Nightpaws: оригинальный лис-маскот в тёмном худи на сливово-бордовом фоне с розовыми и циановыми акцентами",
    "wallpaper.signature": "Создано для C_OS",
    "principles.index": "ПРИНЦИПЫ",
    "principles.title": "Интересно не только<br><em>как выглядит.</em>",
    "principles.oneTitle": "Открыто изнутри",
    "principles.oneCopy": "Ядро, сборка и интерфейс живут в одном репозитории. C_OS приглашает читать код, запускать тесты и задавать вопросы.",
    "principles.link": "Исследовать репозиторий",
    "principles.twoTitle": "Честно про ограничения",
    "principles.twoCopy": "Это исследовательский проект, а не замена ежедневной ОС. Железо, хранилище и совместимость пока имеют строгие рамки.",
    "principles.limits": "Читать текущее состояние",
    "principles.threeTitle": "Уже можно запустить",
    "principles.threeCopy": "Сборки ISO проходят автоматические проверки и QEMU smoke-тесты. Начни с виртуальной машины, не с основного диска.",
    "principles.runs": "Смотреть проверки",
    "architecture.index": "УСТРОЕНО ПРОЗРАЧНО",
    "architecture.eyebrow": "Слои, которые можно проследить",
    "architecture.title": "От железа<br><em>к впечатлению.</em>",
    "architecture.copy": "C_OS соединяет низкоуровневую разработку и интерфейс, которым приятно пользоваться. Между ними — несколько понятных ступеней.",
    "architecture.bootLabel": "ЗАГРУЗКА",
    "architecture.bootTitle": "Питание → GRUB",
    "architecture.bootCopy": "Multiboot1/2 запускает 32-битное ядро; x86_64 входит в long mode через Multiboot2.",
    "architecture.kernelLabel": "ЯДРО",
    "architecture.kernelTitle": "Прерывания, память, устройства",
    "architecture.kernelCopy": "Freestanding C, таймер, PCI, ATA PIO, VFS и драйвер framebuffer — всё в одном читаемом проекте.",
    "architecture.desktopLabel": "РАБОЧИЙ СТОЛ",
    "architecture.desktopTitle": "Окна, приложения, детали",
    "architecture.desktopCopy": "Нативный C/C++ интерфейс: темы, поиск, системные панели, файловый менеджер и терминал.",
    "try.index": "СЛЕДУЮЩИЙ ШАГ",
    "try.eyebrow": "Код открыт. Эксперимент — тоже.",
    "try.title": "Посмотри,<br><em>как начинается C_OS.</em>",
    "try.copy": "Открой репозиторий, проверь свежие сборки и начни с QEMU. Исследуй систему в безопасной виртуальной машине.",
    "try.builds": "Открыть сборки",
    "try.repo": "Перейти в GitHub",
    "try.safetyLabel": "ВАЖНО ПЕРЕД ЗАПУСКОМ",
    "try.safetyTitle": "Сначала — виртуальная машина.",
    "try.safetyCopy": "Установщик рассчитан на пустой legacy IDE/ATA-диск и перезаписывает выбранный носитель. Не запускай установку на диске с нужными данными.",
    "try.safetyLink": "Ограничения установки",
    "footer.note": "Создано из любопытства. Собрано с вниманием к деталям.",
    "menu.label": "Открыть меню",
    "menu.close": "Закрыть меню",
    "language.label": "Switch to English",
    "wallpaper.label": "Выбрать обои"
  },
  en: {
    "meta.title": "C_OS — a system of its own",
    "meta.description": "C_OS is an experimental bare-metal operating system for x86, with its own kernel, desktop and built-in apps.",
    "nav.experience": "Desktop",
    "nav.principles": "Principles",
    "nav.architecture": "Architecture",
    "nav.builds": "Builds",
    "nav.label": "Main navigation",
    "brand.home": "C_OS — back to top",
    "hero.statsLabel": "Key details",
    "hero.eyebrow": "An open experiment in operating systems",
    "hero.titleA": "From the first instruction",
    "hero.titleB": "to a desktop of its own.",
    "hero.lede": "C_OS builds the whole journey itself: bootloader, kernel, interface and apps. Not another skin on top of a familiar OS — a way to see the computer from a different level.",
    "hero.explore": "Explore the desktop",
    "hero.source": "Source code",
    "hero.footnote": "Made to explore. Start in an emulator.",
    "hero.stat1": "architectures",
    "hero.stat2": "original desktop",
    "hero.stat3": "room for ideas",
    "preview.label": "C_OS · NATIVE DESKTOP PREVIEW",
    "preview.demoLabel": "C_OS desktop preview: wallpaper, shortcuts and taskbar",
    "preview.shortcutsLabel": "Desktop shortcuts",
    "preview.taskbarLabel": "C_OS taskbar",
    "preview.start": "Open the app menu",
    "preview.search": "Search",
    "preview.browser": "Browser",
    "preview.files": "Files",
    "preview.editor": "Editor",
    "preview.apps": "Apps",
    "preview.appCenter": "App Center",
    "preview.music": "Music",
    "preview.terminal": "Terminal",
    "preview.monitor": "System Monitor",
    "preview.settings": "Settings",
    "preview.openSettings": "Open Settings",
    "preview.settingsWindow": "Settings",
    "preview.settingsTitle": "C_OS Settings",
    "preview.closeWindow": "Close window",
    "preview.appearanceTab": "Appearance",
    "preview.aboutTab": "About",
    "preview.settingsTabs": "Settings sections",
    "preview.darkMode": "Dark theme",
    "preview.darkOn": "On",
    "preview.darkOff": "Off",
    "preview.toggleTheme": "Toggle appearance theme",
    "preview.accentLabel": "System accent",
    "preview.wallpaperLabel": "Wallpaper",
    "preview.languageLabel": "Interface language",
    "preview.wallpapers": "Desktop wallpaper",
    "preview.menuLabel": "C_OS app menu",
    "preview.menuSearch": "Search apps and settings",
    "preview.pinned": "Pinned",
    "preview.allApps": "All apps",
    "preview.recommended": "Recommended",
    "preview.showcase": "C_OS Showcase",
    "preview.getStarted": "Get started",
    "preview.personalize": "Personalize",
    "preview.welcomeFile": "welcome.txt",
    "preview.recent": "Recent",
    "preview.user": "User",
    "preview.session": "C_OS session",
    "preview.caption": "The wallpaper, shortcuts and dock in this preview mirror the C_OS desktop.",
    "manifesto.index": "THE IDEA",
    "manifesto.eyebrow": "Everything starts small",
    "manifesto.line1": "Not an imitation.",
    "manifesto.line2": "A real journey",
    "manifesto.line3": "from bootloader to desktop.",
    "manifesto.copy": "C_OS explores what happens between pressing the power button and seeing a desktop. Every layer is part of the project, not a black box.",
    "features.eyebrow": "Made in C_OS",
    "features.title": "A system of its own.<br><em>Down to the details.</em>",
    "features.lede": "The technology is not hidden behind the experience — it is part of it.",
    "features.bareTitle": "Built from the ground up",
    "features.bareCopy": "GRUB hands off to a kernel of its own, and C_OS draws its interface on a framebuffer — from the first boot messages to its windows.",
    "features.archTitle": "Two architectures",
    "features.archCopy": "Separate i386 and x86_64 builds. One project, two ways to meet the hardware.",
    "features.shellTitle": "A complete workspace",
    "features.shellCopy": "Windows, search, quick settings, themes and built-in apps — designed as one coherent interface.",
    "features.tagApps": "Apps",
    "features.tagThemes": "Themes",
    "features.tagWindows": "Windows",
    "wallpaper.index": "THE MOOD",
    "wallpaper.eyebrow": "Make it feel like yours",
    "wallpaper.title": "A desktop<br><em>with room to breathe.</em>",
    "wallpaper.copy": "A deep plum base, pink neon and cyan accents give C_OS a playful new character. Five wallpaper moods, plus light and dark themes — without the noise.",
    "wallpaper.cycle": "Preview another palette",
    "wallpaper.alt": "C_OS Nightpaws wallpaper: an original fox mascot in a dark hoodie on a plum background with cyan and pink accents",
    "wallpaper.prismAlt": "C_OS Prism wallpaper: a dark, quiet gradient from plum to blue",
    "wallpaper.pinkAlt": "Pink Orbit wallpaper: a dark rose and violet gradient",
    "wallpaper.violetAlt": "Violet Lift wallpaper: a dark violet-to-blue gradient",
    "wallpaper.orbitAlt": "Original C_OS Orbit wallpaper: a luminous orbital ribbon against midnight indigo",
    "wallpaper.nightpawsAlt": "C_OS Nightpaws wallpaper: an original fox mascot in a dark hoodie on a plum-burgundy background with pink and cyan accents",
    "wallpaper.signature": "Made for C_OS",
    "principles.index": "PRINCIPLES",
    "principles.title": "Curiosity goes beyond<br><em>the way it looks.</em>",
    "principles.oneTitle": "Open by design",
    "principles.oneCopy": "Kernel, build system and interface live in one repository. C_OS invites you to read the code, run the tests and ask questions.",
    "principles.link": "Explore the repository",
    "principles.twoTitle": "Honest about limits",
    "principles.twoCopy": "This is a research project, not a replacement for your daily OS. Hardware, storage and compatibility still have strict limits.",
    "principles.limits": "Read the current status",
    "principles.threeTitle": "Ready to explore",
    "principles.threeCopy": "ISO builds go through automated checks and QEMU smoke tests. Start in a virtual machine, not on your primary disk.",
    "principles.runs": "See the CI checks",
    "architecture.index": "BUILT IN THE OPEN",
    "architecture.eyebrow": "Layers you can follow",
    "architecture.title": "From hardware<br><em>to experience.</em>",
    "architecture.copy": "C_OS connects low-level systems work to an interface that feels considered. Between them are a few clear steps.",
    "architecture.bootLabel": "BOOT",
    "architecture.bootTitle": "Power → GRUB",
    "architecture.bootCopy": "Multiboot1/2 starts the 32-bit kernel; x86_64 enters long mode through Multiboot2.",
    "architecture.kernelLabel": "KERNEL",
    "architecture.kernelTitle": "Interrupts, memory, devices",
    "architecture.kernelCopy": "Freestanding C, timer, PCI, ATA PIO, VFS and framebuffer driver — all in one readable project.",
    "architecture.desktopLabel": "DESKTOP",
    "architecture.desktopTitle": "Windows, apps, details",
    "architecture.desktopCopy": "A native C/C++ interface with themes, search, system panels, file manager and terminal.",
    "try.index": "THE NEXT STEP",
    "try.eyebrow": "Open code. Open experiment.",
    "try.title": "Take a look at<br><em>how C_OS begins.</em>",
    "try.copy": "Open the repository, check the latest builds and start with QEMU. Explore the system in a safe virtual machine.",
    "try.builds": "View build runs",
    "try.repo": "Open GitHub",
    "try.safetyLabel": "BEFORE YOU BOOT",
    "try.safetyTitle": "Start with a virtual machine.",
    "try.safetyCopy": "The installer targets an empty legacy IDE/ATA disk and overwrites the selected device. Never install to a disk that contains data you need.",
    "try.safetyLink": "Installation limitations",
    "footer.note": "Built from curiosity. Made with attention to detail.",
    "menu.label": "Open menu",
    "menu.close": "Close menu",
    "language.label": "Switch to Russian",
    "wallpaper.label": "Choose wallpaper"
  }
};

const languageToggle = document.getElementById("languageToggle");
const menuToggle = document.getElementById("menuToggle");
const siteNav = document.getElementById("siteNav");
const desktopPreview = document.getElementById("desktopPreview");
const previewWindow = document.getElementById("previewWindow");
const previewStartMenu = document.getElementById("previewStartMenu");
const desktopStartButton = document.getElementById("desktopStartButton");
const desktopSearchButton = document.getElementById("desktopSearchButton");
const closePreviewWindow = document.getElementById("closePreviewWindow");
const themeToggle = document.getElementById("themeToggle");
const themeState = document.getElementById("themeState");
const wallpaperRow = document.getElementById("wallpaperRow");
const windowPaletteList = document.getElementById("windowPaletteList");
const wallpaperCurrent = document.getElementById("wallpaperCurrent");
const settingsLanguageValue = document.getElementById("settingsLanguageValue");
const desktopLanguage = document.getElementById("desktopLanguage");
const wallpaperArt = document.getElementById("wallpaperArt");
const wallpaperArtIndex = document.getElementById("wallpaperArtIndex");
const wallpaperCycle = document.getElementById("wallpaperCycle");
const scrollProgress = document.getElementById("scrollProgress");
const paletteOrder = ["prism", "pink", "violet", "orbit", "furline"];
let language = "ru";

try {
  const savedLanguage = localStorage.getItem("cos-site-language");
  if (savedLanguage === "en" || savedLanguage === "ru") language = savedLanguage;
} catch (_) {
  // Private browsing modes can disable storage; the page still works without it.
}

function setLanguage(nextLanguage) {
  language = nextLanguage === "en" ? "en" : "ru";
  document.documentElement.lang = language;
  document.title = copy[language]["meta.title"];
  document.querySelector('meta[name="description"]')?.setAttribute("content", copy[language]["meta.description"]);
  document.querySelector('meta[property="og:title"]')?.setAttribute("content", copy[language]["meta.title"]);
  document.querySelector('meta[property="og:description"]')?.setAttribute("content", copy[language]["meta.description"]);
  document.querySelectorAll("[data-i18n]").forEach((element) => {
    const key = element.dataset.i18n;
    if (copy[language][key]) element.innerHTML = copy[language][key];
  });
  document.querySelectorAll("[data-i18n-aria]").forEach((element) => {
    const key = element.dataset.i18nAria;
    if (copy[language][key]) element.setAttribute("aria-label", copy[language][key]);
  });
  document.querySelectorAll("[data-i18n-alt]").forEach((element) => {
    const key = element.dataset.i18nAlt;
    if (copy[language][key]) element.setAttribute("alt", copy[language][key]);
  });
  document.querySelectorAll(".palette-chip[data-palette]").forEach((button) => {
    button.setAttribute("aria-label", `${copy[language]["wallpaper.label"]}: ${button.textContent.trim()}`);
  });
  if (languageToggle) {
    languageToggle.textContent = language === "ru" ? "EN" : "RU";
    languageToggle.setAttribute("aria-label", copy[language]["language.label"]);
    languageToggle.setAttribute("aria-pressed", language === "en" ? "true" : "false");
  }
  if (themeState) {
    themeState.textContent = copy[language][desktopPreview.dataset.theme === "dark" ? "preview.darkOn" : "preview.darkOff"];
  }
  if (settingsLanguageValue) settingsLanguageValue.textContent = language === "ru" ? "Русский" : "English";
  if (desktopLanguage) desktopLanguage.textContent = language === "ru" ? "RU" : "EN";
  if (desktopPreview && wallpaperArt) setPalette(desktopPreview.dataset.wallpaper);
  try { localStorage.setItem("cos-site-language", language); } catch (_) { /* optional */ }
  updateClocks();
}

function updateClocks() {
  const locale = language === "ru" ? "ru-RU" : "en-GB";
  const now = new Date();
  const time = new Intl.DateTimeFormat(locale, {
    hour: "2-digit",
    minute: "2-digit",
    hour12: false
  }).format(now);
  ["previewClock"].forEach((id) => {
    const node = document.getElementById(id);
    if (node) node.textContent = time;
  });
  const dateNode = document.getElementById("previewToday");
  if (dateNode) {
    const year = now.getFullYear();
    const month = String(now.getMonth() + 1).padStart(2, "0");
    const day = String(now.getDate()).padStart(2, "0");
    dateNode.textContent = `${year}-${month}-${day}`;
  }
}

function closeMobileNav() {
  if (!menuToggle || !siteNav) return;
  menuToggle.setAttribute("aria-expanded", "false");
  menuToggle.setAttribute("aria-label", copy[language]["menu.label"]);
  siteNav.classList.remove("is-open");
}

function setPalette(palette) {
  if (!paletteOrder.includes(palette)) return;
  desktopPreview.dataset.wallpaper = palette;
  wallpaperArt.dataset.palette = palette;
  wallpaperArt.dataset.theme = desktopPreview.dataset.theme;
  const wallpaperNames = {
    prism: "C_OS Prism",
    pink: "Pink Orbit",
    violet: "Violet Lift",
    orbit: "C_OS Orbit",
    furline: "C_OS Nightpaws"
  };
  if (wallpaperArtIndex) {
    const index = { prism: "01", pink: "02", violet: "03", orbit: "04", furline: "05" }[palette];
    wallpaperArtIndex.textContent = `WALLPAPER ${index}`;
  }
  if (wallpaperCurrent) wallpaperCurrent.textContent = wallpaperNames[palette];
  const wallpaperImage = wallpaperArt.querySelector("img");
  if (wallpaperImage && (palette === "orbit" || palette === "furline")) {
    wallpaperImage.src = palette === "furline"
      ? "assets/cos-furline-wallpaper.webp"
      : "assets/cos-orbit-wallpaper.webp";
  }
  const altKey = palette === "furline" ? "wallpaper.nightpawsAlt" : `wallpaper.${palette}Alt`;
  if (wallpaperImage && copy[language][altKey]) wallpaperImage.alt = copy[language][altKey];
  document.querySelectorAll("[data-palette]").forEach((button) => {
    if (button.tagName !== "BUTTON") return;
    const active = button.dataset.palette === palette;
    button.classList.toggle("is-active", active);
    button.setAttribute("aria-pressed", active ? "true" : "false");
  });
}

function setTheme(theme) {
  const nextTheme = theme === "light" ? "light" : "dark";
  desktopPreview.dataset.theme = nextTheme;
  wallpaperArt.dataset.theme = nextTheme;
  if (themeToggle) themeToggle.setAttribute("aria-pressed", nextTheme === "dark" ? "true" : "false");
  if (themeState) themeState.textContent = copy[language][nextTheme === "dark" ? "preview.darkOn" : "preview.darkOff"];
}

function setStartMenu(open) {
  if (!previewStartMenu || !desktopStartButton) return;
  previewStartMenu.hidden = !open;
  desktopStartButton.setAttribute("aria-expanded", open ? "true" : "false");
  desktopSearchButton?.setAttribute("aria-expanded", open ? "true" : "false");
}

function openSettingsPreview() {
  if (!previewWindow) return;
  setStartMenu(false);
  if (windowPaletteList) windowPaletteList.hidden = true;
  wallpaperRow?.setAttribute("aria-expanded", "false");
  previewWindow.hidden = false;
  closePreviewWindow?.focus();
}

languageToggle?.addEventListener("click", () => setLanguage(language === "ru" ? "en" : "ru"));
setLanguage(language);
setTheme(desktopPreview.dataset.theme);
setPalette(desktopPreview.dataset.wallpaper);

desktopStartButton?.addEventListener("click", () => setStartMenu(previewStartMenu.hidden));
desktopSearchButton?.addEventListener("click", () => setStartMenu(true));
closePreviewWindow?.addEventListener("click", () => { previewWindow.hidden = true; });
document.querySelectorAll("[data-open-settings]").forEach((button) => {
  button.addEventListener("click", openSettingsPreview);
});
themeToggle?.addEventListener("click", () => {
  setTheme(desktopPreview.dataset.theme === "dark" ? "light" : "dark");
});
wallpaperRow?.addEventListener("click", () => {
  if (!windowPaletteList) return;
  const open = windowPaletteList.hidden;
  windowPaletteList.hidden = !open;
  wallpaperRow.setAttribute("aria-expanded", open ? "true" : "false");
});

menuToggle?.addEventListener("click", () => {
  const open = menuToggle.getAttribute("aria-expanded") !== "true";
  menuToggle.setAttribute("aria-expanded", open ? "true" : "false");
  menuToggle.setAttribute("aria-label", open ? copy[language]["menu.close"] : copy[language]["menu.label"]);
  siteNav.classList.toggle("is-open", open);
});
siteNav?.querySelectorAll("a").forEach((link) => link.addEventListener("click", closeMobileNav));
document.addEventListener("keydown", (event) => {
  if (event.key === "Escape") {
    closeMobileNav();
    setStartMenu(false);
    if (previewWindow) previewWindow.hidden = true;
  }
});
document.addEventListener("click", (event) => {
  if (siteNav?.classList.contains("is-open") && !siteNav.contains(event.target) && !menuToggle?.contains(event.target)) {
    closeMobileNav();
  }
  if (previewStartMenu && !previewStartMenu.hidden &&
      !previewStartMenu.contains(event.target) &&
      !desktopStartButton?.contains(event.target) &&
      !desktopSearchButton?.contains(event.target)) {
    setStartMenu(false);
  }
});

document.querySelectorAll(".palette-chip[data-palette]").forEach((button) => {
  button.setAttribute("aria-label", `${copy[language]["wallpaper.label"]}: ${button.textContent.trim()}`);
  button.addEventListener("click", () => {
    setPalette(button.dataset.palette);
    if (button.closest(".window-palette-list")) {
      windowPaletteList.hidden = true;
      wallpaperRow.setAttribute("aria-expanded", "false");
    }
  });
});
wallpaperCycle?.addEventListener("click", () => {
  const current = paletteOrder.indexOf(wallpaperArt.dataset.palette);
  setPalette(paletteOrder[(current + 1) % paletteOrder.length]);
});

function updateScrollProgress() {
  if (!scrollProgress) return;
  const maxScroll = document.documentElement.scrollHeight - window.innerHeight;
  const progress = maxScroll > 0 ? Math.min(1, Math.max(0, window.scrollY / maxScroll)) : 0;
  scrollProgress.style.width = `${progress * 100}%`;
}
window.addEventListener("scroll", updateScrollProgress, { passive: true });
window.addEventListener("resize", updateScrollProgress);
updateScrollProgress();
setInterval(updateClocks, 30_000);

if ("IntersectionObserver" in window) {
  const revealObserver = new IntersectionObserver((entries, observer) => {
    entries.forEach((entry) => {
      if (!entry.isIntersecting) return;
      entry.target.classList.add("is-visible");
      observer.unobserve(entry.target);
    });
  }, { threshold: 0.12, rootMargin: "0px 0px -35px 0px" });
  document.querySelectorAll("[data-reveal]").forEach((element) => revealObserver.observe(element));
} else {
  document.querySelectorAll("[data-reveal]").forEach((element) => element.classList.add("is-visible"));
}
