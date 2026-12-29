// SPDX-License-Identifier: Apache-2.0
#include <assert.h>
#include <stdio.h>
#include "../visuals.h"
int main(void) {
    coop_arrow a;
    assert(coop_project(&a, 1, 10, 0, 180, 0));
    assert(fabsf(a.x - 5.04f) < .01f && fabsf(a.y) < .01f && fabsf(a.angle) < .01f);
    assert(coop_project(&a, 1, 10, 0, 90, 90));
    assert(fabsf(a.y - 5.04f) < .01f && fabsf(a.x) < .01f && fabsf(a.angle) < .01f);
    assert(coop_project(&a, 0, 0, -1000, 90, 0) && a.rim && a.y < 80 && a.y > 70);
    assert(coop_project(&a, 0, 0, 0, 0, 0) && !a.rim && a.nearby);
    assert(!coop_project(&a, 1, NAN, 0, 90, 0));
    assert(!coop_project(&a, 8, 0, 1, 90, 0));
    assert(coop_cloth("Mt_Upper_A") && coop_cloth("Mt_Lower"));
    assert(!coop_cloth("Mt_Skin_01") && !coop_cloth("Mt_Hair") && !coop_cloth("Mt_Eye"));
    puts("ok   地图旋转、近距、圆边、非法坐标、材料筛选");
}
