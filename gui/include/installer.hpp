#ifndef COS_INSTALLER_HPP
#define COS_INSTALLER_HPP

namespace cos_installer {

/* Load saved locale/profile preferences without showing any setup screens. */
void load_boot_preferences(void);

/* Interactive Live setup; persistent data is optional and handled by C_OSFS. */
void run_installer(int scr_w, int scr_h);
void run_oobe(int scr_w, int scr_h);

} // namespace cos_installer

#endif
