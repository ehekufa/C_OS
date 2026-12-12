import os
import pathlib
import subprocess
import tempfile
import unittest


REPO_ROOT = pathlib.Path(__file__).resolve().parents[1]
APP_CENTER = REPO_ROOT / "tools" / "alpine" / "c-os-app-center"


class AlpineAppCenterTests(unittest.TestCase):
    def test_messenger_choices_are_installed_with_apk(self):
        with tempfile.TemporaryDirectory() as temp_dir:
            temp = pathlib.Path(temp_dir)
            bin_dir = temp / "bin"
            bin_dir.mkdir()
            calls_file = temp / "dialog-calls"
            apk_log = temp / "apk-log"

            dialog = bin_dir / "dialog"
            dialog.write_text(
                "#!/bin/sh\n"
                "case \" $* \" in\n"
                "  *\" --menu \"*)\n"
                "    n=0; [ -f \"$DIALOG_CALLS\" ] && n=$(cat \"$DIALOG_CALLS\")\n"
                "    n=$((n + 1)); printf '%s' \"$n\" > \"$DIALOG_CALLS\"\n"
                "    if [ \"$n\" -eq 1 ]; then printf '%s\\n' messaging >&2; "
                "else printf '%s\\n' quit >&2; fi\n"
                "    ;;\n"
                "  *\" --checklist \"*) printf '%s\\n' profanity irssi dino nheko mumble weechat >&2 ;;\n"
                "  *\" --msgbox \"*) : ;;\n"
                "esac\n"
                "exit 0\n",
                encoding="utf-8",
            )

            apk = bin_dir / "apk"
            apk.write_text(
                "#!/bin/sh\n"
                "if [ \"${1:-}\" = --print-arch ]; then printf '%s\\n' x86_64; exit 0; fi\n"
                "printf '%s\\n' \"$*\" >> \"$APK_LOG\"\n"
                "exit 0\n",
                encoding="utf-8",
            )

            doas = bin_dir / "doas"
            doas.write_text(
                "#!/bin/sh\n"
                "if [ \"${1:-}\" = apk ]; then shift; exec apk \"$@\"; fi\n"
                "exec \"$@\"\n",
                encoding="utf-8",
            )
            for executable in (dialog, apk, doas):
                executable.chmod(0o755)

            env = os.environ.copy()
            env.update(
                {
                    "PATH": f"{bin_dir}:/usr/bin:/bin",
                    "DIALOG_CALLS": str(calls_file),
                    "APK_LOG": str(apk_log),
                }
            )
            result = subprocess.run(
                ["/bin/sh", str(APP_CENTER)],
                env=env,
                text=True,
                capture_output=True,
                timeout=10,
                check=False,
            )

            self.assertEqual(result.returncode, 0, result.stderr + result.stdout)
            calls = apk_log.read_text(encoding="utf-8").splitlines()
            self.assertIn("update", calls)
            self.assertIn("add --no-progress profanity irssi dino nheko mumble weechat", calls)
            app_center = APP_CENTER.read_text(encoding="utf-8")
            self.assertNotIn("telegram-desktop", app_center)
            for package in ("profanity", "irssi", "dino", "nheko", "mumble", "weechat"):
                self.assertIn(package, app_center)

    def test_lightweight_web_mail_and_video_choices_install_with_apk(self):
        with tempfile.TemporaryDirectory() as temp_dir:
            temp = pathlib.Path(temp_dir)
            bin_dir = temp / "bin"
            bin_dir.mkdir()
            menu_calls = temp / "menu-calls"
            checklist_calls = temp / "checklist-calls"
            apk_log = temp / "apk-log"

            dialog = bin_dir / "dialog"
            dialog.write_text(
                """#!/bin/sh
case " $* " in
  *" --menu "*)
    n=0; [ -f "$MENU_CALLS" ] && n=$(cat "$MENU_CALLS")
    n=$((n + 1)); printf '%s' "$n" > "$MENU_CALLS"
    case "$n" in 1) echo internet >&2 ;; 2) echo video >&2 ;; *) echo quit >&2 ;; esac
    ;;
  *" --checklist "*)
    n=0; [ -f "$CHECKLIST_CALLS" ] && n=$(cat "$CHECKLIST_CALLS")
    n=$((n + 1)); printf '%s' "$n" > "$CHECKLIST_CALLS"
    if [ "$n" -eq 1 ]; then printf '%s\n' netsurf falkon aerc >&2
    else printf '%s\n' mpv wf-recorder >&2; fi
    ;;
  *" --msgbox "*) : ;;
esac
exit 0
""",
                encoding="utf-8",
            )
            apk = bin_dir / "apk"
            apk.write_text(
                """#!/bin/sh
if [ "${1:-}" = --print-arch ]; then printf '%s\n' x86_64; exit 0; fi
printf '%s\n' "$*" >> "$APK_LOG"
exit 0
""",
                encoding="utf-8",
            )
            doas = bin_dir / "doas"
            doas.write_text(
                """#!/bin/sh
if [ "${1:-}" = apk ]; then shift; exec apk "$@"; fi
exec "$@"
""",
                encoding="utf-8",
            )
            for executable in (dialog, apk, doas):
                executable.chmod(0o755)

            env = os.environ.copy()
            env.update(
                {
                    "PATH": f"{bin_dir}:/usr/bin:/bin",
                    "MENU_CALLS": str(menu_calls),
                    "CHECKLIST_CALLS": str(checklist_calls),
                    "APK_LOG": str(apk_log),
                }
            )
            result = subprocess.run(
                ["/bin/sh", str(APP_CENTER)],
                env=env,
                text=True,
                capture_output=True,
                timeout=10,
                check=False,
            )

            self.assertEqual(result.returncode, 0, result.stderr + result.stdout)
            calls = apk_log.read_text(encoding="utf-8").splitlines()
            self.assertIn("add --no-progress netsurf falkon aerc", calls)
            self.assertIn("add --no-progress mpv wf-recorder", calls)
            app_center = APP_CENTER.read_text(encoding="utf-8")
            for package in ("netsurf", "falkon", "aerc", "mpv", "wf-recorder"):
                self.assertIn(package, app_center)
            self.assertIn("QtWebEngine runtime", app_center)

    def test_launcher_retries_sway_with_software_renderer(self):
        launcher = REPO_ROOT / "tools" / "alpine" / "c-os-launcher"
        with tempfile.TemporaryDirectory() as temp_dir:
            temp = pathlib.Path(temp_dir)
            bin_dir = temp / "bin"
            bin_dir.mkdir()
            menu_calls = temp / "menu-calls"
            sway_log = temp / "sway-log"

            dialog = bin_dir / "dialog"
            dialog.write_text(
                "#!/bin/sh\n"
                "case \" $* \" in\n"
                "  *\" --menu \"*)\n"
                "    n=0; [ -f \"$MENU_CALLS\" ] && n=$(cat \"$MENU_CALLS\")\n"
                "    n=$((n + 1)); echo \"$n\" > \"$MENU_CALLS\"\n"
                "    if [ \"$n\" -eq 1 ]; then echo desktop >&2; else echo shell >&2; fi\n"
                "    ;;\n"
                "esac\n"
                "exit 0\n",
                encoding="utf-8",
            )
            sway = bin_dir / "sway"
            sway.write_text(
                "#!/bin/sh\n"
                "echo \"renderer=${WLR_RENDERER:-unset} software=${LIBGL_ALWAYS_SOFTWARE:-unset} "
                "gl=${MESA_GL_VERSION_OVERRIDE:-unset} cursors=${WLR_NO_HARDWARE_CURSORS:-unset}\" "
                ">> \"$SWAY_LOG\"\n"
                "[ \"${WLR_RENDERER:-}\" = pixman ]\n",
                encoding="utf-8",
            )
            doas = bin_dir / "doas"
            doas.write_text("#!/bin/sh\nexit 0\n", encoding="utf-8")
            fake_id = bin_dir / "id"
            fake_id.write_text(
                "#!/bin/sh\n"
                "[ \"${1:-}\" = -u ] || exit 1\n"
                "echo 1000\n",
                encoding="utf-8",
            )
            for executable in (dialog, sway, doas, fake_id):
                executable.chmod(0o755)

            env = os.environ.copy()
            for name in (
                "WLR_RENDERER",
                "LIBGL_ALWAYS_SOFTWARE",
                "MESA_GL_VERSION_OVERRIDE",
                "WLR_NO_HARDWARE_CURSORS",
            ):
                env.pop(name, None)
            env.update(
                {
                    "PATH": f"{bin_dir}:/usr/bin:/bin",
                    "MENU_CALLS": str(menu_calls),
                    "SWAY_LOG": str(sway_log),
                }
            )
            result = subprocess.run(
                ["/bin/sh", str(launcher)],
                env=env,
                text=True,
                capture_output=True,
                timeout=10,
                check=False,
            )

            self.assertEqual(result.returncode, 0, result.stderr + result.stdout)
            calls = sway_log.read_text(encoding="utf-8").splitlines()
            self.assertEqual(len(calls), 2, calls)
            self.assertIn("renderer=unset", calls[0])
            self.assertIn("gl=3.3", calls[0])
            self.assertIn("cursors=1", calls[0])
            self.assertIn("renderer=pixman", calls[1])
            self.assertIn("software=1", calls[1])
            self.assertIn("gl=3.3", calls[1])
            self.assertIn("cursors=1", calls[1])


if __name__ == "__main__":
    unittest.main()
