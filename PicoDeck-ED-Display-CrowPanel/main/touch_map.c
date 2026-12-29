#include "touch_map.h"

#include <math.h>
#include <string.h>

void touch_map_apply(const float m[6], int raw_x, int raw_y, int *x, int *y) {
    *x = (int)lroundf(m[0] * raw_x + m[1] * raw_y + m[2]);
    *y = (int)lroundf(m[3] * raw_x + m[4] * raw_y + m[5]);
}

bool touch_map_fit(const touch_point_t *points, int count, int tolerance,
                   float m[6]) {
    if (count < 3) return false;
    /* Least squares around the center of the readings */
    double cx = 0, cy = 0, tx = 0, ty = 0;
    for (int i = 0; i < count; ++i) {
        cx += points[i].raw_x;
        cy += points[i].raw_y;
        tx += points[i].x;
        ty += points[i].y;
    }
    cx /= count, cy /= count, tx /= count, ty /= count;
    double xx = 0, xy = 0, yy = 0, ax = 0, ay = 0, bx = 0, by = 0;
    for (int i = 0; i < count; ++i) {
        double x = points[i].raw_x - cx, y = points[i].raw_y - cy;
        xx += x * x;
        xy += x * y;
        yy += y * y;
        ax += x * (points[i].x - tx);
        ay += y * (points[i].x - tx);
        bx += x * (points[i].y - ty);
        by += y * (points[i].y - ty);
    }
    double determinant = xx * yy - xy * xy;
    /* All in one place or in one line: nothing to calculate from */
    if (xx < 1e4 || yy < 1e4 || determinant < 0.05 * xx * yy) return false;

    float fit[6];
    fit[0] = (float)((ax * yy - ay * xy) / determinant);
    fit[1] = (float)((ay * xx - ax * xy) / determinant);
    fit[2] = (float)(tx - fit[0] * cx - fit[1] * cy);
    fit[3] = (float)((bx * yy - by * xy) / determinant);
    fit[4] = (float)((by * xx - bx * xy) / determinant);
    fit[5] = (float)(ty - fit[3] * cx - fit[4] * cy);
    for (int i = 0; i < count; ++i) {
        int x, y;
        touch_map_apply(fit, points[i].raw_x, points[i].raw_y, &x, &y);
        int dx = x - points[i].x, dy = y - points[i].y;
        if (dx * dx + dy * dy > tolerance * tolerance) return false;
    }
    memcpy(m, fit, sizeof(fit));
    return true;
}
