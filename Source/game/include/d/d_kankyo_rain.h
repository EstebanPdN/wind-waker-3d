#ifndef D_KANKYO_D_KANKYO_RAIN_H
#define D_KANKYO_D_KANKYO_RAIN_H

#include "dolphin/types.h"

struct DOUBLE_POS {
    f64 x, y, z;
};

struct cXyz;

void dKyr_drawSun();
void dKyr_drawLenzflare();
void dKyr_drawRain();
void dKyr_drawSibuki();
void drawPoison();
void dKyr_drawHousi();
void dKyr_drawKazanbai();
void dKyr_drawSnow();
void dKyr_drawStar();
void drawWave();
void drawCloudShadow();
void drawVrkumo();
void dKyr_thunder_init();
void dKyr_thunder_move();
void dKyr_poison_light_colision();
void dKyr_wind_init();
void dKyr_wind_move();
void dKyr_sun_move();
void dKyr_lenzflare_move();
void dKyr_rain_init();
void dKyr_rain_move();
void dKyr_snow_move();
void dKyr_kazanbai_move();
void dKyr_snow_init();
void dKyr_star_init();
void dKyr_star_move();
void poison_init();
void poison_move();
void dKyr_housi_move();
void cloud_shadow_move();
void vrkumo_move();
void wave_move();
void dKyr_get_vectle_calc(cXyz*, cXyz*, cXyz*);
BOOL dKyr_poison_live_check();
BOOL dKyr_moon_arrival_check();
void dKyr_kazanbai_tamari_move();

#endif /* D_KANKYO_D_KANKYO_RAIN_H */
