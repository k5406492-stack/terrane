/* What lies in the calculator's on-chip memory while the game draws. The
 * renderer's small tables and its stack always; beside them there is room for either the busiest 150 KB of its
 * code (tools/chip_code.py) or the picture. The picture is, mostly; the code saves 1 to 2 ms a picture more where many
 * shaped blocks and creatures are drawn: in villages and forests. */
#ifndef CHIPCODE_NSPIRE_H
#define CHIPCODE_NSPIRE_H

/* The tables and the picture into `chip` (onchip_start); 0: everything back where it was
 * loaded. Between pictures only. screen_buffer() is another place afterwards. */
void chip_lay(void *chip);
/* Before each picture: how many pieces the last one had (render_pieces). The code or the picture changes places with
 * the other when it has been its turn for a while; 1 if they did (screen_buffer()). */
int chip_lay_for(int pieces);
/* a line for the log */
const char *chip_lay_info(void);

#endif
