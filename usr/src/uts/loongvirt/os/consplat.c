#include <sys/consplat.h>
#include <sys/ddi.h>
#include <sys/framebuffer.h>
#include <sys/mkdev.h>
#include <sys/param.h>
#include <sys/proc.h>
#include <sys/rgb.h>
#include <sys/stat.h>
#include <sys/sunddi.h>

char *
plat_stdinpath(void)
{
	static char path[MAXPATHLEN];
	major_t major;

	if (plat_stdin_is_keyboard())
		return (plat_kbdpath());
	if (path[0] != '\0')
		return (path);
	major = ddi_name_to_major("asy");
	if (major == (major_t)-1 || i_ddi_attach_hw_nodes("asy") != DDI_SUCCESS ||
	    ddi_dev_pathname(makedevice(major, 0), S_IFCHR, path) != DDI_SUCCESS)
		return (NULL);
	return (path);
}

char *
plat_stdoutpath(void)
{
	char *path = plat_fbpath();

	return (path != NULL ? path : plat_stdinpath());
}

char *
plat_kbdpath(void)
{
	return (NULL);
}

char *
plat_mousepath(void)
{
	return (NULL);
}

char *
plat_fbpath(void)
{
	static char path[MAXPATHLEN];
	major_t major;

	if (fb_info.paddr == 0)
		return (NULL);
	if (path[0] != '\0')
		return (path);
	major = ddi_name_to_major("efifb");
	if (major == (major_t)-1 ||
	    i_ddi_attach_hw_nodes("efifb") != DDI_SUCCESS ||
	    ddi_dev_pathname(makedevice(major, 0), S_IFCHR, path) != DDI_SUCCESS)
		return (NULL);
	return (path);
}

char *
plat_diagpath(void)
{
	return (NULL);
}

int
plat_stdin_is_keyboard(void)
{
	char *console;
	boolean_t keyboard;

	if (plat_fbpath() == NULL ||
	    ddi_prop_lookup_string(DDI_DEV_T_ANY, ddi_root_node(),
	    DDI_PROP_DONTPASS, "console", &console) != DDI_PROP_SUCCESS)
		return (0);
	keyboard = strcmp(console, "text") == 0;
	ddi_prop_free(console);
	return (keyboard);
}

int
plat_stdout_is_framebuffer(void)
{
	return (plat_fbpath() != NULL);
}

int
plat_support_serial_kbd_and_ms(void)
{
	return (0);
}

int
plat_use_polled_debug(void)
{
	return (0);
}

void
plat_tem_get_colors(uint8_t *fg, uint8_t *bg)
{
	*fg = fb_info.paddr != 0 ? fb_info.fg_color : sun_white;
	*bg = fb_info.paddr != 0 ? fb_info.bg_color : sun_black;
}

void
plat_tem_get_inverses(int *inverse, int *inverse_screen)
{
	*inverse = 0;
	*inverse_screen = 0;
}

void
plat_tem_get_prom_font_size(int *height, int *top)
{
	*height = fb_info.font_height;
	*top = fb_info.terminal_origin.y;
}

void
plat_tem_get_prom_size(size_t *rows, size_t *cols)
{
	*rows = fb_info.terminal.y;
	*cols = fb_info.terminal.x;
}

void
plat_tem_hide_prom_cursor(void)
{
}

void
plat_tem_get_prom_pos(uint32_t *row, uint32_t *col)
{
	*row = fb_info.cursor.pos.y;
	*col = fb_info.cursor.pos.x;
}
