#include <sys/consplat.h>
#include <sys/ddi.h>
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
	return (plat_stdinpath());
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
	return (NULL);
}

char *
plat_diagpath(void)
{
	return (NULL);
}

int
plat_stdin_is_keyboard(void)
{
	return (0);
}

int
plat_stdout_is_framebuffer(void)
{
	return (0);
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
	*fg = sun_white;
	*bg = sun_black;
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
	*height = 0;
	*top = 0;
}

void
plat_tem_get_prom_size(size_t *rows, size_t *cols)
{
	*rows = 0;
	*cols = 0;
}

void
plat_tem_hide_prom_cursor(void)
{
}

void
plat_tem_get_prom_pos(uint32_t *row, uint32_t *col)
{
	*row = 0;
	*col = 0;
}
