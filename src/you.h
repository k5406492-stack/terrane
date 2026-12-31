/* You, as the cameras behind and in front of you see you (game.h, CAM_*): a
 * figure of boxes in the skins of skins.h, with a pack on its back, our own. It strides with the steps the
 * eyes sway to, swings its arm with the hand (hand.h), and holds what the hand holds.
 * Standing still it doesn't move at all, so the picture can stay on the screen (still.h). */
#pragma once
#include "hand.h"
#include "player.h"
#include "render.h"

#define YOU_BOXES 32

typedef struct {
    int yaw;                 /* the body's; the head looks where you look */
    int air, swim;           /* how much it is in the air, or swimming: 0 .. 256 */
    int paddle;              /* where in a stroke */
    int unseen;              /* a potion hides you: no boxes at all */
    int sits, seat_yaw, row; /* in a boat (boat.h): which way it points, and where the oars are */
} You;

/* The skins made from the pictures of blocks (skins.h): once, after a texture pack is in. */
void you_skins(void);
void you_reset(You *y, const Player *p);
void you_update(You *y, const Player *p, int dt_ms);
/* The boxes, in the order to draw them for a camera at cam (RBox.same); hurt: tinted red. */
int you_boxes(const You *y, const Player *p, const Hand *h, int hurt, const World *w,
              const Camera *cam, RBox *out, int max);
