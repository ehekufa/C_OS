#ifndef COS_INSTALLER_HPP
#define COS_INSTALLER_HPP

namespace cos_installer {

/* Interactive, RAM-only first-boot setup flow. */
void run_installer(int scr_w, int scr_h);
void run_oobe(int scr_w, int scr_h);

} // namespace cos_installer

#endif
