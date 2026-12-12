const copy = {
  ru: {
    "meta.title": "C_OS Linux — Alpine x86_64",
    "meta.description": "C_OS Linux — экспериментальная Alpine Linux x86_64 система с Wayland/Sway, C_OS Launcher и App Center.",
    "brand.home": "C_OS Linux — наверх",
    "nav.label": "Основная навигация",
    "nav.system": "Система",
    "nav.apps": "Приложения",
    "nav.checks": "Проверки",
    "nav.builds": "Сборки",
    "language.label": "Switch to English",
    "menu.label": "Открыть меню",
    "menu.close": "Закрыть меню",
    "hero.eyebrow": "ALPINE LINUX 3.25 · x86_64",
    "hero.titleA": "Linux, без лишнего.",
    "hero.titleB": "Свой путь к рабочему столу.",
    "hero.lede": "C_OS Linux — компактная экспериментальная система на Alpine с Wayland/Sway, Launcher и App Center. Приложения устанавливаются по выбору, а не занимают место в образе заранее.",
    "hero.actionBuilds": "Открыть сборки",
    "hero.actionSource": "Исходный код",
    "hero.note": "ISO считается проверенным только после успешного CI: лимит размера и загрузка в QEMU.",
    "profile.label": "Профиль C_OS Linux",
    "profile.caption": "LIVE IMAGE PROFILE",
    "profile.subtitle": "Минимальная база · рабочий стол по выбору",
    "profile.desktop": "foot · wofi · waybar",
    "profile.tools": "Launcher · App Center",
    "profile.budget": "ЛИМИТ ISO",
    "facts.label": "Ключевые характеристики",
    "facts.arch": "архитектура",
    "facts.session": "сеанс Sway",
    "facts.packages": "пакеты Alpine",
    "facts.iso": "жёсткий предел ISO",
    "system.eyebrow": "ПРОСТАЯ ОСНОВА",
    "system.title": "Alpine в основе. Только нужное на старте.",
    "system.lede": "Настоящее Linux-ядро и пользовательское окружение Alpine. C_OS добавляет собственный Launcher, App Center и готовый профиль Sway.",
    "system.cardDesktop": "Wayland и Sway",
    "system.cardDesktopCopy": "Sway, foot, wofi и waybar формируют лёгкий графический сеанс; приложения можно выбирать отдельно.",
    "system.cardLauncher": "C_OS Launcher",
    "system.cardLauncherCopy": "Текстовое меню для старта рабочего стола, сети, App Center и штатной настройки Alpine.",
    "system.cardApps": "App Center",
    "system.cardAppsCopy": "Выбранные программы загружаются из Alpine repositories через apk, не раздувая базовый ISO.",
    "apps.eyebrow": "ПО ТВОЕМУ ВЫБОРУ",
    "apps.title": "Сначала минимум. Остальное — через apk.",
    "apps.lede": "Каталог оставляет лёгкие варианты рядом с полнофункциональными приложениями. Выбор пакета запускает его установку.",
    "apps.details": "Пакеты и ограничения",
    "apps.web": "Веб",
    "apps.webNote": " лёгкий, но с ограничениями",
    "apps.webFull": " — дополнительные браузеры",
    "apps.mail": "Почта",
    "apps.mailNote": " — терминальный клиент",
    "apps.mailFull": " — полноценный GUI",
    "apps.chat": "Чаты",
    "apps.chatNote": " — XMPP и IRC в терминале",
    "apps.media": "Видео",
    "apps.mediaNote": " — плеер и запись экрана",
    "apps.mediaFull": " — опционально, крупнее",
    "runtime.eyebrow": "СЕТЬ И ГРАФИКА",
    "runtime.title": "Запасной путь, если железо капризничает.",
    "runtime.network": "Проводная сеть",
    "runtime.networkCopy": "Live overlay запрашивает DHCP для eth0. Для Wi-Fi могут понадобиться инструменты и firmware именно твоего адаптера.",
    "runtime.graphics": "Software-renderer fallback",
    "runtime.graphicsCopy": "Mesa Gallium включает llvmpipe; если обычный запуск Sway не удаётся, Launcher повторяет запуск с Pixman. Это не заменяет проверку конкретной видеокарты.",
    "checks.eyebrow": "ПРОВЕРКА В CI",
    "checks.title": "Измеряем образ. Не обещаем на словах.",
    "checks.copy": "Workflow собирает Alpine ISO, проверяет предел 300 000 000 байт и запускает его в QEMU до init. Реальный DHCP, Sway и GPU требуют отдельных проверок.",
    "checks.action": "Смотреть CI и артефакты",
    "footer.note": "Экспериментальная система на Alpine Linux. Проверяй ISO в виртуальной машине."
  },
  en: {
    "meta.title": "C_OS Linux — Alpine x86_64",
    "meta.description": "C_OS Linux is an experimental Alpine Linux x86_64 system with Wayland/Sway, C_OS Launcher, and App Center.",
    "brand.home": "C_OS Linux — back to top",
    "nav.label": "Primary navigation",
    "nav.system": "System",
    "nav.apps": "Apps",
    "nav.checks": "Checks",
    "nav.builds": "Builds",
    "language.label": "Switch to Russian",
    "menu.label": "Open menu",
    "menu.close": "Close menu",
    "hero.eyebrow": "ALPINE LINUX 3.25 · x86_64",
    "hero.titleA": "Linux, without the extra weight.",
    "hero.titleB": "A desktop on your terms.",
    "hero.lede": "C_OS Linux is a compact experimental Alpine system with Wayland/Sway, a launcher, and an app center. Install the apps you choose instead of packing them into the image up front.",
    "hero.actionBuilds": "View builds",
    "hero.actionSource": "Source code",
    "hero.note": "Treat an ISO as verified only after CI passes its size gate and QEMU boot check.",
    "profile.label": "C_OS Linux profile",
    "profile.caption": "LIVE IMAGE PROFILE",
    "profile.subtitle": "Minimal base · desktop when you need it",
    "profile.desktop": "foot · wofi · waybar",
    "profile.tools": "Launcher · App Center",
    "profile.budget": "ISO LIMIT",
    "facts.label": "Key specifications",
    "facts.arch": "architecture",
    "facts.session": "Sway session",
    "facts.packages": "Alpine packages",
    "facts.iso": "hard ISO limit",
    "system.eyebrow": "A SMALL BASE",
    "system.titleA": "Alpine underneath.",
    "system.titleB": "Only the essentials at boot.",
    "system.lede": "A real Linux kernel and Alpine userland. C_OS adds its own launcher, app center, and a ready-to-use Sway profile.",
    "system.cardDesktop": "Wayland and Sway",
    "system.cardDesktopCopy": "Sway, foot, wofi, and waybar make a light graphical session; choose additional apps separately.",
    "system.cardLauncher": "C_OS Launcher",
    "system.cardLauncherCopy": "A text menu for starting the desktop, configuring networking, opening App Center, or running Alpine setup.",
    "system.cardApps": "App Center",
    "system.cardAppsCopy": "Selected applications install from Alpine repositories with apk, keeping the base ISO lean.",
    "apps.eyebrow": "CHOOSE WHAT YOU NEED",
    "apps.title": "Start small. Add the rest with apk.",
    "apps.lede": "Lightweight options sit alongside full-featured applications. Selecting a package starts its installation.",
    "apps.details": "Packages and trade-offs",
    "apps.web": "Web",
    "apps.webNote": " lightweight, with limitations",
    "apps.webFull": " — optional browsers",
    "apps.mail": "Email",
    "apps.mailNote": " — terminal client",
    "apps.mailFull": " — full desktop client",
    "apps.chat": "Chat",
    "apps.chatNote": " — terminal XMPP and IRC",
    "apps.media": "Video",
    "apps.mediaNote": " — player and screen recorder",
    "apps.mediaFull": " — optional, larger install",
    "runtime.eyebrow": "NETWORK AND GRAPHICS",
    "runtime.title": "A fallback when the hardware is fussy.",
    "runtime.network": "Wired networking",
    "runtime.networkCopy": "The live overlay requests DHCP on eth0. Wi-Fi may need tools and firmware for your specific adapter.",
    "runtime.graphics": "Software-renderer fallback",
    "runtime.graphicsCopy": "Mesa Gallium includes llvmpipe. If the normal Sway launch fails, the launcher retries with Pixman. This does not replace testing your particular GPU.",
    "checks.eyebrow": "CI CHECKS",
    "checks.title": "Measure the image. Don't just promise.",
    "checks.copy": "The workflow builds the Alpine ISO, enforces a 300,000,000-byte limit, and boots it in QEMU through init. Real DHCP, Sway, and GPU checks still need separate validation.",
    "checks.action": "View CI and artifacts",
    "footer.note": "An experimental Alpine Linux system. Test the ISO in a virtual machine."
  }
};

const languageToggle = document.getElementById("languageToggle");
const menuToggle = document.getElementById("menuToggle");
const siteNav = document.getElementById("siteNav");
let language = "ru";

try {
  const saved = localStorage.getItem("cos-linux-site-language");
  if (saved === "ru" || saved === "en") language = saved;
} catch (_) {
  // The page remains usable when browser storage is disabled.
}

function setLanguage(next) {
  language = next === "en" ? "en" : "ru";
  document.documentElement.lang = language;
  document.title = copy[language]["meta.title"];
  document.querySelector('meta[name="description"]')?.setAttribute("content", copy[language]["meta.description"]);
  document.querySelector('meta[property="og:title"]')?.setAttribute("content", copy[language]["meta.title"]);
  document.querySelector('meta[property="og:description"]')?.setAttribute("content", copy[language]["meta.description"]);

  document.querySelectorAll("[data-i18n]").forEach((element) => {
    const translated = copy[language][element.dataset.i18n];
    if (translated) element.textContent = translated;
  });
  document.querySelectorAll("[data-i18n-aria]").forEach((element) => {
    const translated = copy[language][element.dataset.i18nAria];
    if (translated) element.setAttribute("aria-label", translated);
  });
  if (languageToggle) {
    languageToggle.textContent = language === "ru" ? "EN" : "RU";
    languageToggle.setAttribute("aria-pressed", language === "en" ? "true" : "false");
  }
  try { localStorage.setItem("cos-linux-site-language", language); } catch (_) { /* optional */ }
}

function closeMenu() {
  if (!menuToggle || !siteNav) return;
  menuToggle.setAttribute("aria-expanded", "false");
  menuToggle.setAttribute("aria-label", copy[language]["menu.label"]);
  siteNav.classList.remove("is-open");
}

languageToggle?.addEventListener("click", () => setLanguage(language === "ru" ? "en" : "ru"));
menuToggle?.addEventListener("click", () => {
  const open = menuToggle.getAttribute("aria-expanded") !== "true";
  menuToggle.setAttribute("aria-expanded", open ? "true" : "false");
  menuToggle.setAttribute("aria-label", copy[language][open ? "menu.close" : "menu.label"]);
  siteNav?.classList.toggle("is-open", open);
});
siteNav?.querySelectorAll("a").forEach((link) => link.addEventListener("click", closeMenu));
setLanguage(language);
