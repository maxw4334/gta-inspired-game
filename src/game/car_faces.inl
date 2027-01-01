    // ------------------------------------------------------------ faces and tails
    // A car may name its "face" and "rear" in data/vehicles.json; otherwise it wears the one of its style. Heights are
    // counted down from the edge of the bonnet or boot, so that the same face fits a low nose and a tall one.
    bool face(const char* f) const { return d.face == f; }
    bool tailIs(const char* f) const { return (d.rear.empty() ? d.face : d.rear) == f; }
    float brow(float a) const { vec2 o, n; along(a, o, n); return topAt(o.y) - ground - s.edge; }
    void strip(MeshBuilder& mb, float a0, float a1, float down0, float down1, float lift, vec3 col, MatParams m) const {
        int nu = lowDetail ? 4 : std::max(2, (int)std::ceil(std::fabs(a1 - a0) / .04f)), nv = lowDetail ? 1 : std::max(1, (int)std::ceil(std::fabs(down1 - down0) / .05f));
        grid(mb, nu, nv, [&](float u, float v) { float a = lerpf(a0, a1, u); return skin(a, Y(brow(a) - lerpf(down1, down0, v)), lift + (lowDetail ? .006f : 0.f)); }, col, m);
    }
    // slim lamp under the bonnet edge: housing, projectors, a bright line along the top, indicator outside
    void slimLamp(float a0, float a1, float d0, float d1, int lenses, float line = .012f) {
        if (lowDetail) { strip(out.trim, a0, a1, d0, d1, .006f, rgb(0xfff4e0), HEAD); return; }
        strip(out.trim, a0, a1, d0, d1, .0045f, rgb(0x15171a), GLOSS);
        float w = a1 - a0, h = d1 - d0, top = d0 + h * .08f + line;
        if (line > 0) strip(out.trim, a0 + w * .02f, a1 - w * .02f, d0 + h * .06f, top, .0085f, rgb(0xf4f8ff), HEAD);
        for (int i = 0; i < lenses; i++) {
            float x0 = a0 + w * (.06f + .72f * i / lenses), x1 = x0 + w * .72f / lenses - .02f;
            strip(out.trim, x0, x1, top + h * .12f, d1 - h * .12f, .0070f, rgb(0xfff4e0), HEAD);
            strip(out.trim, lerpf(x0, x1, .3f), lerpf(x0, x1, .7f), top + h * .22f, d1 - h * .24f, .0090f, rgb(0x90989e), CHROMED);
        }
        strip(out.trim, a0 + w * .84f, a1 - w * .03f, top + h * .12f, d1 - h * .12f, .0070f, rgb(0xff9018), TURN);
    }
    void slimTail(float x0, float x1, float d0, float d1) { // arcs from the tail's centre, outward
        const float E = total();
        if (lowDetail) { strip(out.trim, E - x1, E - x0, d0, d1, .006f, rgb(0xc01008), TAIL); return; }
        float w = x1 - x0, h = d1 - d0;
        strip(out.trim, E - x1, E - x0, d0, d1, .0045f, rgb(0x300808), GLOSS);
        strip(out.trim, E - x1 + w * .04f, E - x0 - w * .03f, d0 + h * .10f, d0 + h * .56f, .0075f, rgb(0xc01008), TAIL);
        strip(out.trim, E - x0 - w * .30f, E - x0 - w * .03f, d0 + h * .62f, d1 - h * .10f, .0075f, rgb(0xf0f0ec), REV);
        strip(out.trim, E - x1 + w * .04f, E - x0 - w * .34f, d0 + h * .62f, d1 - h * .10f, .0075f, rgb(0xff6a10), TURN);
    }
    bool faceLamps() {
        const float c = W * .5f;
        if (face("bar")) { // a thin line from side to side under the edge of the hood, the lamps themselves low in the black
            strip(out.trim, 0, c + .31f, .018f, .062f, .0045f, rgb(0x0e1012), GLOSS); strip(out.trim, 0, c + .29f, .026f, .050f, .010f, rgb(0xf4f8ff), HEAD); strip(out.trim, c + .14f, c + .29f, .054f, .064f, .010f, rgb(0xff9018), TURN);
            const float y = s.sill + .27f; lay(out.trim, {c - .24f, y + .020f}, {c + .10f, y}, {c + .13f, y + .085f}, {c - .20f, y + .078f}, .010f, rgb(0x15171a), GLOSS); lay(out.trim, {c - .22f, y + .026f}, {c + .07f, y + .010f}, {c + .09f, y + .074f}, {c - .19f, y + .070f}, .014f, rgb(0xfff8ec), HEAD); // the lamps proper, low at the corners
        } else if (face("edge")) { strip(out.trim, c - .02f, c + .02f, .012f, .040f, .010f, rgb(0xf4f8ff), HEAD); strip(out.trim, c + .03f, c + .12f, .012f, .034f, .010f, rgb(0xff9018), TURN); const float y = s.sill + .25f; lay(out.trim, {c - .34f, y}, {c - .06f, y}, {c - .06f, y + .045f}, {c - .34f, y + .045f}, .010f, rgb(0xfff4e0), HEAD);
        } else if (face("slit")) { slimLamp(c - .34f, c + .30f, .034f, .092f, 4, .010f); strip(out.trim, 0, c - .33f, .034f, .062f, .0055f, rgb(0x15171a), GLOSS);
        } else if (face("hook")) { // drawn round the corner like the head of a shark: a bright line over it and back under
            strip(out.trim, c - .30f, c + .34f, .030f, .135f, .0045f, rgb(0x121416), GLOSS); strip(out.trim, c - .28f, c + .33f, .036f, .056f, .010f, rgb(0xf4f8ff), HEAD); strip(out.trim, c - .28f, c - .245f, .056f, .130f, .010f, rgb(0xf4f8ff), HEAD); strip(out.trim, c - .28f, c - .02f, .114f, .130f, .010f, rgb(0xf4f8ff), HEAD); strip(out.trim, c + .04f, c + .28f, .112f, .126f, .010f, rgb(0xff9018), TURN); if (!lowDetail) for (int i = 0; i < 3; i++) strip(out.trim, c - .20f + i * .12f, c - .12f + i * .12f, .068f, .100f, .009f, rgb(0xfff4e0), HEAD);
        } else if (face("blade")) slimLamp(c - .40f, c + .26f, .030f, .100f, 3, .014f);
        else if (face("hex")) slimLamp(c - .38f, c + .30f, .022f, .120f, 2);
        else if (face("round")) {
            float x = c - .19f, y = brow(x) - .165f;
            roundLamp(x, y, .098f);
            strip(out.trim, c - .04f, c + .04f, .10f, .23f, .010f, rgb(0xff9018), TURN);
        } else if (face("crown")) {
            float h = is("suv") ? .30f : .17f;
            slimLamp(c - .33f, c + .10f, .025f, h * .45f, 2, .010f);
            strip(out.trim, c - .10f, c - .05f, h * .55f, h * 1.6f, .009f, rgb(0xf4f8ff), HEAD); // a line of light down the bumper
        } else if (face("pony")) slimLamp(c - .30f, c + .20f, .040f, .135f, 2, .010f);
        else if (face("smile")) { float x = c - .15f; roundLamp(x, brow(x) - .115f, .092f); strip(out.trim, c + .02f, c + .10f, .20f, .235f, .008f, rgb(0xff9018), TURN); }
        else if (face("work")) {
            float x0 = c - .27f, x1 = c + .13f, h = is("pickup") ? .27f : .19f;
            if (!lowDetail) strip(out.trim, x0, x1, .025f, h, .0045f, rgb(0x15171a), GLOSS);
            strip(out.trim, x0 + .01f, x1 - .01f, .032f, .058f, .0085f, rgb(0xf4f8ff), HEAD);     // a bracket of light
            strip(out.trim, x1 - .04f, x1 - .012f, .058f, h - .03f, .0085f, rgb(0xf4f8ff), HEAD);
            strip(out.trim, x0 + .10f, x1 - .01f, h - .032f, h - .008f, .0085f, rgb(0xff9018), TURN);
            for (int i = 0; i < 2; i++) strip(out.trim, x0 + .03f + i * .15f, x0 + .15f + i * .15f, .075f, h - .05f, .008f, rgb(0xfff4e0), HEAD);
        } else if (face("mid")) { // swept up the wings
            lay(out.trim, {c - .20f, .50f}, {c + .12f, .555f}, {c + .42f, .690f}, {c + .30f, .690f}, .0045f, rgb(0x15171a), GLOSS);
            lay(out.trim, {c - .16f, .512f}, {c + .13f, .562f}, {c + .36f, .672f}, {c + .33f, .678f}, .009f, rgb(0xf4f8ff), HEAD);
            lay(out.trim, {c - .06f, .485f}, {c + .10f, .515f}, {c + .10f, .535f}, {c - .06f, .505f}, .009f, rgb(0xff9018), TURN);
        } else if (face("pixel")) { // two squares of light a side, with a fine grid over them
            const float x0 = c - .42f, x1 = c + .04f;
            strip(out.trim, x0, x1 + .10f, .055f, .185f, .0045f, rgb(0x15171a), GLOSS);
            for (int i = 0; i < 2; i++) for (int k = 0; k < (lowDetail ? 1 : 4); k++) {
                const float a = x0 + .015f + i * .245f, w = .215f;
                if (lowDetail) strip(out.trim, a, a + w, .065f, .175f, .008f, rgb(0xfff4e0), HEAD);
                else { strip(out.trim, a + (k & 1) * w * .5f, a + ((k & 1) + 1) * w * .5f - .012f, .064f + (k >> 1) * .058f, .064f + (k >> 1) * .058f + .048f, .008f, rgb(0xfff4e0), HEAD); }
            }
            for (int k = 0; k < 2; k++) strip(out.trim, x1 + .045f, x1 + .090f, .070f + k * .055f, .115f + k * .055f, .008f, rgb(0xff9018), TURN);
        } else if (face("mesh")) { // the lamps you notice are part of the grille; the ones that light the road sit below
            strip(out.trim, c - .20f, c + .10f, .27f, .36f, .0045f, rgb(0x15171a), GLOSS);
            for (int i = 0; i < 2; i++) strip(out.trim, c - .18f + i * .13f, c - .07f + i * .13f, .285f, .345f, .008f, rgb(0xfff4e0), HEAD);
            strip(out.trim, c + .15f, c + .27f, .065f, .085f, .009f, rgb(0xff9018), TURN);
        } else if (face("nordic")) {
            slimLamp(c - .36f, c + .24f, .020f, .135f, 2, 0.f);
            strip(out.trim, c - .33f, c + .19f, .070f, .088f, .0105f, rgb(0xf4f8ff), HEAD); strip(out.trim, c + .10f, c + .125f, .030f, .125f, .0105f, rgb(0xf4f8ff), HEAD);
        } else if (face("stately") || face("brougham") || face("tower")) { // big plain lamps, squared off, an amber corner of their own
            const float x0 = face("tower") ? c - .34f : c - .42f, x1 = c + .15f, d0 = .030f, d1 = face("brougham") ? .150f : .170f;
            strip(out.trim, x0, x1 + .12f, d0, d1, .0045f, rgb(0x2a2d31), GLOSS);
            for (int i = 0; i < 2; i++) { const float a = lerpf(x0, x1, i * .5f) + .012f, b = lerpf(x0, x1, (i + 1) * .5f) - .012f; strip(out.trim, a, b, d0 + .012f, d1 - .012f, .0075f, rgb(0xfff4e0), HEAD); if (!lowDetail) for (float k : {.33f, .66f}) strip(out.trim, lerpf(a, b, k) - .003f, lerpf(a, b, k) + .003f, d0 + .014f, d1 - .014f, .0088f, rgb(0xb8bcc0), CHROMED); }
            strip(out.trim, x1 + .006f, x1 + .112f, d0 + .012f, d1 - .012f, .0075f, rgb(0xff9018), TURN);
        } else if (face("boxer")) {
            slimLamp(c - .36f, c + .27f, .028f, .150f, 2, 0.f);
            strip(out.trim, c - .33f, c - .08f, .036f, .050f, .0105f, rgb(0xf4f8ff), HEAD); strip(out.trim, c - .34f, c - .32f, .036f, .140f, .0105f, rgb(0xf4f8ff), HEAD); strip(out.trim, c - .33f, c - .08f, .126f, .140f, .0105f, rgb(0xf4f8ff), HEAD);
        } else if (face("frame")) {
            slimLamp(c - .36f, c + .28f, .024f, .105f, 3, 0.f);
            for (int i = 0; i < (lowDetail ? 1 : 9); i++) { const float a = c - .34f + i * .058f; strip(out.trim, a, a + (lowDetail ? .5f : .042f), .108f, .122f, .009f, rgb(0xf4f8ff), HEAD); } // a dotted line of light below
        } else if (face("ranger")) {
            const float x = c - .17f, y = brow(x) - .20f; roundLamp(x, y, .094f);
            auto small = [&](float dy, float r, vec3 col, MatParams m) { const float a = c + .015f; grid(out.trim, lowDetail ? 6 : 14, 1, [&](float u, float v) { float t = u * 2 * PI; return skin(a + std::cos(t) * r * v, Y(y + dy + std::sin(t) * r * v), .012f); }, col, m); };
            small(.055f, .034f, rgb(0xff9018), TURN); small(-.055f, .030f, rgb(0xfff4e0), HEAD);
        } else if (face("twin")) {
            strip(out.trim, 0, c + .22f, .035f, .150f, .0045f, rgb(0x15171a), GLOSS);
            for (int i = 0; i < 2; i++) { const float a = c - .36f + i * .25f; for (int k = 0; k < (lowDetail ? 1 : 3); k++) { const float o = k * .022f; lay(out.trim, {a + o * 2.6f, brow(a) - .140f}, {a + o * 2.6f + (lowDetail ? .16f : .030f), brow(a) - .140f}, {a + .045f + o * 2.6f + (lowDetail ? .16f : .030f), brow(a) - .046f}, {a + .045f + o * 2.6f, brow(a) - .046f}, .009f, rgb(0xf4f8ff), HEAD); } }
            strip(out.trim, c + .16f, c + .27f, .160f, .176f, .009f, rgb(0xff9018), TURN);
        } else return false;
        return true;
    }
    bool tailLamps() {
        const float c = W * .5f, E = total();
        if (tailIs("bar")) { // blocks of red from side to side, thicker at the corners
            strip(out.trim, E - c - .20f, E, .030f, .112f, .0045f, rgb(0x240606), GLOSS); const int n = lowDetail ? 1 : 15; const float a = E - c + .22f, b = E - .02f; for (int i = 0; i < n; i++) strip(out.trim, lerpf(a, b, (i + .07f) / n), lerpf(a, b, (i + .93f) / n), .058f, .082f, .009f, rgb(0xd01408), TAIL);
            strip(out.trim, E - c - .18f, E - c + .19f, .042f, .078f, .009f, rgb(0xd01408), TAIL); strip(out.trim, E - c - .18f, E - c + .06f, .084f, .104f, .009f, rgb(0xff6a10), TURN); strip(out.trim, E - c + .07f, E - c + .19f, .084f, .104f, .009f, rgb(0xf0f0ec), REV);
        } else if (tailIs("edge")) { strip(out.trim, E - c - .03f, E, .020f, .040f, .010f, rgb(0xd01408), TAIL); strip(out.trim, E - c - .03f, E - c + .12f, .046f, .060f, .010f, rgb(0xff6a10), TURN); strip(out.trim, E - c + .14f, E - c + .24f, .046f, .060f, .010f, rgb(0xf0f0ec), REV);
        } else if (tailIs("thin")) { strip(out.trim, E - c - .22f, E, .036f, .098f, .0045f, rgb(0x240606), GLOSS); strip(out.trim, E - c - .20f, E, .046f, .062f, .009f, rgb(0xd01408), TAIL); strip(out.trim, E - c - .20f, E - c + .14f, .066f, .078f, .009f, rgb(0xff6a10), TURN); strip(out.trim, E - c + .16f, E - c + .28f, .066f, .084f, .009f, rgb(0xf0f0ec), REV);
        } else if (tailIs("stack")) { // tall clusters up the corners
            strip(out.trim, E - c - .06f, E - c + .12f, .010f, .300f, .0045f, rgb(0xb8bcc0), GLOSS); strip(out.trim, E - c - .05f, E - c + .11f, .020f, .130f, .009f, rgb(0xc01008), TAIL); strip(out.trim, E - c - .05f, E - c + .11f, .145f, .205f, .009f, rgb(0xff6a10), TURN); strip(out.trim, E - c - .05f, E - c + .11f, .220f, .285f, .009f, rgb(0xf0f0ec), REV);
        } else if (tailIs("blade")) slimTail(c - .38f, c + .22f, .035f, .120f);
        else if (tailIs("hex")) { slimTail(c - .44f, c + .22f, .030f, .150f); }
        else if (tailIs("round")) slimTail(c - .13f, c + .02f, .10f, .34f);
        else if (tailIs("crown")) {
            if (is("suv")) { float x = E - c + .02f; strip(out.trim, x - .055f, x + .055f, .01f, .56f, .0045f, rgb(0x300808), GLOSS); strip(out.trim, x - .040f, x + .040f, .02f, .36f, .0085f, rgb(0xc01008), TAIL); strip(out.trim, x - .040f, x + .040f, .37f, .45f, .0085f, rgb(0xff6a10), TURN); strip(out.trim, x - .040f, x + .040f, .46f, .55f, .0085f, rgb(0xf0f0ec), REV); }
            else slimTail(c - .42f, c + .16f, .030f, .135f);
        } else if (tailIs("pony")) {
            for (int i = 0; i < 2; i++) strip(out.trim, E - c - .16f, E - .30f, .055f + i * .060f, .085f + i * .060f, .009f, rgb(0xc01008), TAIL);
            strip(out.trim, E - c - .16f, E - c + .04f, .172f, .192f, .009f, rgb(0xff6a10), TURN); strip(out.trim, E - .42f, E - .30f, .172f, .192f, .009f, rgb(0xf0f0ec), REV);
        } else if (tailIs("smile")) {
            float x = c - .10f, a = E - x, y = brow(a) - .13f;
            auto disc = [&](float r, float lift, vec3 col, MatParams m) { grid(out.trim, lowDetail ? 8 : 20, 1, [&](float u, float v) { float t = u * 2 * PI; return skin(a + std::cos(t) * r * v, Y(y + std::sin(t) * r * v), lift); }, col, m); };
            if (!lowDetail) disc(.092f, .005f, CHROME, CHROMED);
            disc(.080f, .010f, rgb(0xc01008), TAIL); if (!lowDetail) { disc(.045f, .014f, rgb(0xff6a10), TURN); disc(.022f, .017f, rgb(0xf0f0ec), REV); }
        } else if (tailIs("work")) slimTail(c - .15f, c + .09f, .04f, is("pickup") ? .40f : .22f);
        else if (tailIs("mid")) for (int i = 0; i < 2; i++) slimTail(c - .40f + i * .27f, c - .16f + i * .27f, .045f, .125f);
        else if (tailIs("pixel")) {
            for (int i = 0; i < (lowDetail ? 1 : 5); i++) for (int k = 0; k < (lowDetail ? 1 : 2); k++) {
                const float x = lowDetail ? c - .30f : c - .30f + i * .082f, w = lowDetail ? .40f : .066f, h = lowDetail ? .13f : .058f;
                strip(out.trim, E - x - w, E - x, .055f + k * .070f, .055f + k * .070f + h, .008f, i == 4 ? rgb(0xff6a10) : i == 0 && k ? rgb(0xf0f0ec) : rgb(0xc01008), i == 4 ? TURN : i == 0 && k ? REV : TAIL);
            }
        } else if (tailIs("nordic")) { // tall, up by the window, with a foot turned in along the lid
            strip(out.trim, E - c - .09f, E - c + .06f, .012f, .330f, .0045f, rgb(0x300808), GLOSS);
            strip(out.trim, E - c - .08f, E - c - .02f, .020f, .240f, .008f, rgb(0xc01008), TAIL); strip(out.trim, E - c - .08f, E - c + .28f, .205f, .240f, .008f, rgb(0xc01008), TAIL);
            strip(out.trim, E - c - .08f, E - c + .05f, .252f, .285f, .008f, rgb(0xff6a10), TURN); strip(out.trim, E - c - .08f, E - c + .05f, .292f, .322f, .008f, rgb(0xf0f0ec), REV);
        } else if (tailIs("stately")) slimTail(c - .50f, c + .14f, .040f, .185f);
        else if (tailIs("brougham")) { // blades on the corners
            strip(out.trim, E - c - .10f, E - c + .02f, .010f, .330f, .0045f, CHROME, CHROMED);
            strip(out.trim, E - c - .085f, E - c + .005f, .022f, .215f, .009f, rgb(0xc01008), TAIL); strip(out.trim, E - c - .085f, E - c + .005f, .222f, .268f, .009f, rgb(0xff6a10), TURN); strip(out.trim, E - c - .085f, E - c + .005f, .275f, .318f, .009f, rgb(0xf0f0ec), REV);
        } else if (tailIs("boxer")) {
            slimTail(c - .30f, c + .20f, .040f, .165f);
            strip(out.trim, E - c - .19f, E - c - .165f, .045f, .160f, .0105f, rgb(0xff5040), TAIL); strip(out.trim, E - c - .17f, E - c + .10f, .045f, .058f, .0105f, rgb(0xff5040), TAIL);
        } else if (tailIs("frame")) slimTail(c - .42f, c + .24f, .035f, .125f);
        else if (tailIs("tower")) { // up both sides of the rear window, right to the roof
            auto pane = [&](float g0, float g1, vec3 col, MatParams m, float lift) { grid(out.trim, 3, lowDetail ? 1 : 6, [&](float u, float v) { return house(lerpf(1.945f, 2.055f, u), lerpf(g0, g1, v), lift); }, col, m); };
            if (!lowDetail) pane(.0f, .93f, rgb(0x300808), GLOSS, .006f);
            pane(.30f, .90f, rgb(0xc01008), TAIL, .011f); pane(.16f, .28f, rgb(0xff6a10), TURN, .011f); pane(.03f, .14f, rgb(0xf0f0ec), REV, .011f);
            strip(out.trim, E - c - .09f, E - c + .05f, .005f, .200f, .006f, rgb(0xc01008), TAIL);
        } else if (tailIs("twin")) {
            slimTail(c - .62f, c + .24f, .050f, .120f);
        } else return false;
        return true;
    }
    // black opening with fine bars, from the centre out: wide at the top (w1) or at the bottom (w0)
    void mouth(float w0, float w1, float y0, float y1, int bars, vec3 bar, float thick) {
        lay(out.trim, {0, y0}, {w0, y0}, {w1, y1}, {0, y1}, .005f, BLACK, MatParams());
        for (int i = 0; i < bars; i++) { float t = (i + .5f) / bars; band(out.trim, 0, lerpf(w0, w1, t) - .02f, lerpf(y0, y1, t) - thick * .5f, lerpf(y0, y1, t) + thick * .5f, .009f, bar, GLOSS); }
    }
    void badge2(float d_) { if (!lowDetail) { const float E = total(); pod(out.trim, skin(E - .001f, Y(brow(E)) - d_, .012f).p, vec3(.060f, .022f, .010f), CHROME, CHROMED, .8f, 1); } }
    void badge(float y) { if (!lowDetail) pod(out.trim, skin(0, Y(y), .012f).p, vec3(.055f, .026f, .010f), CHROME, CHROMED, .8f, 1); }
    bool faceFront() {
        const float c = W * .5f, top = brow(0), sill = s.sill; const vec3 plastic = rgb(0x1f2124);
        if (face("bar")) { // painted down to a wide black jaw
            mouth(c - .24f, c - .25f, sill + .290f, sill + .345f, 2, rgb(0x2c2f34), .006f); if (!lowDetail) for (float x = .03f; x < c - .26f; x += .030f) band(out.trim, x - .004f, x + .004f, sill + .293f, sill + .342f, .010f, rgb(0x3a3d42), GLOSS); // a comb of slats between the lamps
            lay(out.trim, {0, sill + .005f}, {c + .02f, sill + .005f}, {c - .10f, sill + .085f}, {0, sill + .070f}, .007f, BLACK, GLOSS); lay(out.trim, {c + .06f, sill + .03f}, {c + .15f, sill + .05f}, {c + .17f, sill + .30f}, {c + .13f, sill + .26f}, .006f, BLACK, GLOSS); band(out.trim, 0, c - .04f, sill + .008f, sill + .040f, .022f, rgb(0x9aa0a6), CHROMED); plate(sill + .18f, true); badge(top - .075f);
        } else if (face("edge")) { // one line of light right across, and a flat plate under it
            strip(out.trim, 0, c - .015f, .012f, .030f, .010f, rgb(0xf4f8ff), HEAD); band(out.trim, 0, c + .10f, sill, sill + .21f, .030f, rgb(0x1e2022), MatParams()); band(out.trim, 0, c - .05f, sill + .24f, sill + .30f, .006f, BLACK, GLOSS); plate(sill + .13f, true);
        } else if (face("slit")) { mouth(c - .30f, c - .40f, sill + .15f, top - .070f, 7, rgb(0x2a2d31), .007f); lay(out.trim, {c - .10f, sill + .06f}, {c + .08f, sill + .06f}, {c + .07f, sill + .17f}, {c - .03f, sill + .15f}, .006f, BLACK, GLOSS); band(out.trim, 0, c - .16f, sill + .03f, sill + .10f, .006f, BLACK, MatParams()); badge(top - .105f);
        } else if (face("hook")) { mouth(c - .12f, c - .26f, sill + .05f, sill + .22f, 4, rgb(0x2c2f34), .008f); strip(out.trim, 0, c - .32f, .048f, .060f, .006f, rgb(0x15171a), GLOSS); badge(top - .085f); for (int i = 0; i < 1; i++) lay(out.trim, {c - .02f, sill + .08f}, {c + .05f, sill + .09f}, {c + .07f, sill + .28f}, {c + .04f, sill + .28f}, .006f, BLACK, GLOSS);
        } else if (face("blade")) { // no grille to speak of: a line of light from lamp to lamp, air through the bumper
            strip(out.trim, 0, c - .39f, .040f, .056f, .009f, rgb(0xf4f8ff), HEAD);
            mouth(c - .16f, c - .30f, sill + .055f, sill + .165f, 2, rgb(0x2c2f34), .008f);
            lay(out.trim, {c - .04f, sill + .08f}, {c + .03f, sill + .08f}, {c + .05f, sill + .30f}, {c + .02f, sill + .30f}, .006f, BLACK, MatParams());
            badge(top - .10f);
        } else if (face("hex")) {
            float y0 = sill + .10f, y1 = top - .035f, ym = lerpf(y0, y1, .55f);
            lay(out.trim, {0, y0 - .012f}, {c - .57f, y0 - .012f}, {c - .43f, ym}, {0, ym}, .004f, BLACK, GLOSS); lay(out.trim, {0, ym}, {c - .43f, ym}, {c - .50f, y1 + .010f}, {0, y1 + .010f}, .004f, BLACK, GLOSS);
            mouth(c - .59f, c - .45f, y0, ym, 5, rgb(0x34373c), .009f); mouth(c - .45f, c - .52f, ym, y1, 4, rgb(0x34373c), .009f);
            lay(out.trim, {c - .34f, sill + .07f}, {c + .08f, sill + .08f}, {c + .10f, sill + .22f}, {c - .24f, sill + .17f}, .006f, BLACK, MatParams());
            band(out.trim, 0, c + .30f, sill, sill + .035f, .022f, BLACK, GLOSS); // splitter
            badge(lerpf(ym, y1, .55f));
        } else if (face("round")) {
            strip(out.trim, 0, c - .03f, .045f, .285f, .006f, BLACK, GLOSS);
            for (int i = 0; i < 2; i++) strip(out.trim, 0, c - .33f, .10f + i * .085f, .125f + i * .085f, .012f, rgb(0x6a6e74), GLOSS);
            band(out.trim, 0, c + .16f, sill + .06f, sill + .25f, .055f, plastic, MatParams()); // steel bumper, tow hooks
            band(out.trim, 0, c - .42f, sill + .115f, sill + .185f, .058f, BLACK, MatParams());
            if (!lowDetail) { pod(out.trim, skin(c - .30f, Y(sill + .15f), .075f).p, vec3(.022f, .034f, .03f), rgb(0xb02018), GLOSS, .5f); lay(out.trim, {c - .18f, sill + .12f}, {c - .06f, sill + .12f}, {c - .06f, sill + .18f}, {c - .18f, sill + .18f}, .060f, rgb(0xf0f0e0), HEAD); }
        } else if (face("crown")) {
            float y0 = is("suv") ? .50f : sill + .13f, y1 = top - .025f, x = c - (is("suv") ? .38f : .46f);
            lay(out.trim, {0, y0 - .022f}, {x - .02f, y0 - .022f}, {x + .02f, y1 + .012f}, {0, y1 + .012f}, .004f, CHROME, CHROMED);
            mouth(x - .05f, x - .005f, y0, y1 - .010f, is("suv") ? 6 : 7, CHROME, is("suv") ? .016f : .008f);
            mouth(c - .22f, c - .16f, sill + .05f, sill + (is("suv") ? .16f : .10f), 1, rgb(0x34373c), .010f);
            badge(y1 - .045f);
        } else if (face("pony")) {
            strip(out.trim, 0, c - .28f, .035f, .150f, .005f, BLACK, MatParams());
            for (int i = 0; i < 3; i++) strip(out.trim, 0, c - .30f, .056f + i * .032f, .064f + i * .032f, .008f, rgb(0x3c4046), GLOSS);
            mouth(c - .30f, c - .20f, sill + .06f, sill + .20f, 3, rgb(0x34373c), .008f);
            lay(out.trim, {c - .12f, sill + .08f}, {c + .06f, sill + .09f}, {c + .06f, sill + .20f}, {c - .06f, sill + .18f}, .006f, BLACK, MatParams());
            band(out.trim, 0, c + .34f, sill, sill + .030f, .026f, BLACK, GLOSS);
        } else if (face("smile")) {
            strip(out.trim, 0, c - .34f, .055f, .068f, .008f, CHROME, CHROMED); badge(top - .062f);
            mouth(c - .34f, c - .20f, sill + .06f, sill + .17f, 2, rgb(0x50545a), .010f);
        } else if (face("work")) {
            float y0 = is("pickup") ? .62f : .50f, y1 = top - .025f, x = c - .29f;
            mouth(x - .04f, x, y0, y1, is("pickup") ? 6 : 4, rgb(0x2c2f34), .016f);
            band(out.trim, 0, x - .02f, lerpf(y0, y1, .5f) - .032f, lerpf(y0, y1, .5f) + .032f, .016f, is("pickup") ? rgb(0x26282c) : rgb(0x8a8e94), GLOSS); badge(lerpf(y0, y1, .5f) + .001f);
            mouth(c - .18f, c - .24f, sill + .12f, sill + .22f, 1, rgb(0x34373c), .010f);
            band(out.trim, 0, c + .30f, sill, sill + .10f, .014f, plastic, MatParams()); band(out.trim, 0, c - .46f, sill + .01f, sill + .11f, .020f, STEEL, CHROMED); // skid plate
        } else if (face("mid")) {
            lay(out.trim, {c - .46f, .20f}, {c + .16f, .22f}, {c + .20f, .43f}, {c - .30f, .36f}, .006f, BLACK, MatParams());
            for (int i = 0; i < 2; i++) lay(out.trim, {c - .40f, .245f + i * .055f}, {c + .15f, .270f + i * .055f}, {c + .15f, .280f + i * .055f}, {c - .40f, .255f + i * .055f}, .011f, rgb(0x34373c), GLOSS);
            band(out.trim, 0, c - .52f, .19f, .27f, .006f, BLACK, MatParams());
            band(out.trim, 0, c + .40f, .125f, .155f, .020f, BLACK, GLOSS); badge(.47f);
        } else if (face("pixel")) {
            strip(out.trim, 0, c - .41f, .055f, .185f, .0045f, rgb(0x15171a), GLOSS);
            for (int i = 0; i < 6 && !lowDetail; i++) strip(out.trim, .04f + i * .075f, .075f + i * .075f, .110f, .122f, .008f, rgb(0xf4f8ff), HEAD);
            mouth(c - .10f, c - .34f, sill + .05f, sill + .20f, 3, rgb(0x34373c), .008f);
            for (float k : {0.f, 1.f}) lay(out.trim, {lerpf(c - .30f, c - .06f, k) - .05f, sill + .26f - .13f * k}, {c - .02f, sill + .10f}, {c - .02f, sill + .12f}, {lerpf(c - .30f, c - .06f, k) - .05f, sill + .28f - .13f * k}, .008f, rgb(0x8a9096), GLOSS);
            badge(top - .235f);
        } else if (face("mesh")) {
            strip(out.trim, 0, c + .12f, .030f, .215f, .004f, rgb(0x0b0c0d), GLOSS);
            const int nx = 13; const float step = (c + .10f) / nx;
            if (!lowDetail) for (int row = 0; row < 4; row++) for (int i = 0; i < nx; i++) { // facets, the outer ones lit
                const float a = (i + .5f + (row & 1) * .5f) * step, dn = .053f + row * .045f, w = step * .42f, h = .017f; if (a + w > c + .11f) continue;
                const bool lit = i >= 8 && i < 12 && row < 3; const float y = brow(a) - dn;
                lay(out.trim, {a - w * .35f, y - h}, {a + w, y - h}, {a + w * .35f, y + h}, {a - w, y + h}, .008f, lit ? rgb(0xf4f8ff) : rgb(0x4a4e54), lit ? HEAD : GLOSS);
            }
            mouth(c - .22f, c - .28f, sill + .05f, sill + .15f, 2, rgb(0x34373c), .010f); badge(top - .055f);
        } else if (face("nordic")) {
            const float y1 = top - .020f, y0 = sill + .20f, x = c - .44f;
            lay(out.trim, {0, y0 - .012f}, {x - .01f, y0 - .012f}, {x + .02f, y1 + .010f}, {0, y1 + .010f}, .004f, CHROME, CHROMED); mouth(x - .03f, x, y0, y1, 0, BLACK, 0);
            if (!lowDetail) for (float a = .03f; a < x - .03f; a += .052f) band(out.trim, a - .006f, a + .006f, y0 + .008f, y1 - .008f, .011f, rgb(0xb8bcc0), CHROMED);
            mouth(c - .20f, c - .26f, sill + .045f, sill + .13f, 2, rgb(0x34373c), .008f); badge(lerpf(y0, y1, .5f));
        } else if (face("stately")) {
            const float y1 = top - .022f, y0 = sill + .215f, x = c - .50f;
            lay(out.trim, {0, y0 - .016f}, {x - .02f, y0 - .016f}, {x + .02f, y1 + .012f}, {0, y1 + .012f}, .004f, CHROME, CHROMED); mouth(x - .04f, x, y0, y1, 6, rgb(0x9a9ea2), .007f);
            band(out.trim, 0, c + .32f, sill + .165f, sill + .182f, .012f, CHROME, CHROMED); mouth(c - .30f, c - .30f, sill + .05f, sill + .12f, 1, rgb(0x34373c), .008f); badge(y1 - .03f);
        } else if (face("brougham")) {
            const float y1 = top - .018f, y0 = sill + .24f, x = c - .46f;
            lay(out.trim, {0, y0 - .014f}, {x + .012f, y0 - .014f}, {x + .012f, y1 + .012f}, {0, y1 + .012f}, .004f, CHROME, CHROMED); mouth(x, x, y0, y1, 4, CHROME, .006f);
            if (!lowDetail) for (float a = .038f; a < x; a += .076f) band(out.trim, a - .003f, a + .003f, y0, y1, .010f, CHROME, CHROMED);
            band(out.trim, 0, c + .34f, sill + .10f, sill + .205f, .016f, CHROME, CHROMED); band(out.trim, 0, c + .32f, sill + .135f, sill + .165f, .020f, BLACK, MatParams());
        } else if (face("boxer")) {
            const float y1 = top - .030f; mouth(c - .50f, c - .42f, y1 - .115f, y1, 2, rgb(0x34373c), .008f); strip(out.trim, 0, c - .43f, .080f, .092f, .013f, CHROME, CHROMED); badge(y1 - .056f);
            mouth(c - .22f, c - .34f, sill + .05f, sill + .20f, 3, rgb(0x34373c), .009f);
            lay(out.trim, {c - .12f, sill + .06f}, {c + .08f, sill + .07f}, {c + .08f, sill + .24f}, {c - .02f, sill + .22f}, .006f, BLACK, MatParams());
            if (!lowDetail) grid(out.trim, 14, 1, [&](float u, float v) { float t = u * 2 * PI; return skin(c - .005f + std::cos(t) * .042f * v, Y(sill + .145f + std::sin(t) * .042f * v), .012f); }, rgb(0xe8ecf0), HEAD);
        } else if (face("frame")) { // one deep grille from bonnet to bumper in a bright frame
            const float y1 = top - .028f, y0 = sill + .075f, x1 = c - .50f, x0 = c - .60f, ym = lerpf(y0, y1, .62f), xm = c - .47f;
            lay(out.trim, {0, y0 - .014f}, {x0 + .01f, y0 - .014f}, {xm + .016f, ym}, {0, ym}, .004f, CHROME, CHROMED); lay(out.trim, {0, ym}, {xm + .016f, ym}, {x1 + .012f, y1 + .012f}, {0, y1 + .012f}, .004f, CHROME, CHROMED);
            mouth(x0, xm, y0, ym, 5, rgb(0x3a3e44), .008f); mouth(xm, x1, ym, y1, 3, rgb(0x3a3e44), .008f);
            if (!lowDetail) for (float a = .05f; a < x0; a += .10f) band(out.trim, a - .004f, a + .004f, y0 + .01f, y1 - .01f, .0085f, rgb(0x3a3e44), GLOSS);
            lay(out.trim, {c - .36f, sill + .05f}, {c + .10f, sill + .06f}, {c + .12f, sill + .20f}, {c - .28f, sill + .13f}, .006f, BLACK, MatParams()); badge(y1 - .05f);
        } else if (face("ranger")) {
            strip(out.trim, 0, c - .33f, .070f, .330f, .006f, rgb(0x191b1d), MatParams()); for (int i = 0; i < 4 && !lowDetail; i++) strip(out.trim, .02f, c - .36f, .100f + i * .058f, .116f + i * .058f, .011f, rgb(0x5c6066), GLOSS);
            band(out.trim, 0, c + .10f, sill + .05f, sill + .20f, .060f, rgb(0x2a2c2f), GLOSS); badge(top - .045f);
        } else if (face("twin")) {
            for (float a : {.075f, .235f}) { // two tall, narrow frames of light side by side
                const float w = .062f, y1 = top - .020f, y0 = top - .300f;
                lay(out.trim, {a - w, y0}, {a + w, y0}, {a + w, y1}, {a - w, y1}, .0055f, rgb(0xe8eef4), HEAD); lay(out.trim, {a - w + .013f, y0 + .013f}, {a + w - .013f, y0 + .013f}, {a + w - .013f, y1 - .013f}, {a - w + .013f, y1 - .013f}, .0075f, rgb(0x15171a), GLOSS);
            }
            mouth(c - .14f, c - .30f, sill + .05f, sill + .17f, 2, rgb(0x34373c), .008f);
        } else if (face("tower")) {
            const float y1 = top - .022f, y0 = sill + .22f, x = c - .42f;
            lay(out.trim, {0, y0 - .014f}, {x + .012f, y0 - .014f}, {x + .012f, y1 + .012f}, {0, y1 + .012f}, .004f, CHROME, CHROMED); mouth(x, x, y0, y1, 0, BLACK, 0);
            if (!lowDetail) for (float a = .04f; a < x; a += .062f) band(out.trim, a - .004f, a + .004f, y0 + .006f, y1 - .006f, .010f, rgb(0x6a6e74), GLOSS); badge(lerpf(y0, y1, .5f));
            mouth(c - .24f, c - .28f, sill + .05f, sill + .14f, 2, rgb(0x34373c), .008f);
        } else return false;
        if (is("pickup")) plate(sill + .17f, true);
        return true;
    }
    void pipe(float x, float y, float r) {
        float ez = skin(total() - x, Y(std::max(y, s.sill + .03f)), 0).p.z; vec3 a(x, Y(y), ez + .10f), b(x, Y(y), ez - .030f);
        grid(out.trim, lowDetail ? 6 : 16, 1, [&](float u, float v) { float t = u * 2 * PI; vec3 n(std::cos(t), std::sin(t), 0); return Pt{glm::mix(a, b, v) + n * r, n}; }, STEEL, CHROMED);
        grid(out.trim, lowDetail ? 6 : 16, 1, [&](float u, float v) { float t = u * 2 * PI; return Pt{vec3(b.x + std::cos(t) * r * v, b.y + std::sin(t) * r * v, b.z + .010f), vec3(0, 0, -1)}; }, BLACK, MatParams());
    }
    void diffuser(float half, float h) {
        const float E = total();
        band(out.trim, E - half, E, s.sill, s.sill + h, .010f, BLACK, GLOSS);
        if (!lowDetail) for (float x : {.14f, .30f, .46f}) if (x < half - .1f) band(out.trim, E - x - .007f, E - x + .007f, s.sill, s.sill + h * .8f, .034f, BLACK, GLOSS);
    }
    bool faceRear() {
        const float c = W * .5f, E = total(), sill = s.sill;
        if (tailIs("bar")) { lay(out.trim, {E - c - .02f, sill + .01f}, {E, sill + .01f}, {E, sill + .25f}, {E - c + .16f, sill + .25f}, .006f, rgb(0x1a1c1e), MatParams()); if (!lowDetail) for (int i = 0; i < 5; i++) band(out.trim, E - c + .18f, E, sill + .07f + i * .032f, sill + .078f + i * .032f, .010f, rgb(0x3c4044), GLOSS); band(out.trim, E - c + .02f, E, sill, sill + .035f, .020f, rgb(0x8c9298), CHROMED); plate(sill + .17f, false); badge2(.070f);
        } else if (tailIs("edge")) { band(out.trim, E - c - .08f, E, sill, sill + .22f, .030f, rgb(0x1e2022), MatParams()); plate(sill + .13f, false); if (!lowDetail) { seam(E - c + .05f, .56f, E, .56f, .006f); seam(E - c + .05f, .56f, E - c + .05f, 1.12f, .006f); }
        } else if (tailIs("thin")) { diffuser(c - .12f, .13f); plate(sill + .25f, false);
        } else if (tailIs("stack")) { lay(out.trim, {E - c + .16f, .70f}, {E, .70f}, {E, .845f}, {E - c + .14f, .845f}, .0055f, rgb(0x101214), MatParams(MAT_GLASS)); plate(.60f, false); // a second window under the edge of the first
        } else if (tailIs("blade")) {
            strip(out.trim, E - c + .37f, E, .058f, .076f, .009f, rgb(0xc01008), TAIL);
            diffuser(c - .10f, .13f); plate(sill + .27f, false);
            if (form("wagon")) for (float x : {c - .30f, c - .44f}) pipe(x, sill + .055f, .042f);
        } else if (tailIs("hex")) {
            diffuser(c - .16f, .14f); plate(form("hatch") ? sill + .32f : .62f, false);
            for (float x : {c - .28f, c - .40f}) pipe(x, sill + .055f, .042f);
        } else if (tailIs("round")) { // the spare rides on the tailgate
            band(out.trim, E - c - .10f, E, sill + .06f, sill + .24f, .055f, rgb(0x1f2124), MatParams());
            float y = .98f, zb = skin(E, Y(y), 0).p.z, r = d.wheelRadius * .94f; int n = lowDetail ? 12 : 28;
            auto ring = [&](float r0, float z0, float r1, float z1, vec3 col, MatParams m) { vec3 k = glm::normalize(vec3(0, z1 - z0, r0 - r1)); grid(out.trim, n, 1, [&](float u, float v) { float t = (u - .5f) * PI; float q = lerpf(r0, r1, v); return Pt{vec3(std::cos(t) * q, Y(y) + std::sin(t) * q, zb - lerpf(z0, z1, v)), glm::normalize(vec3(std::cos(t) * k.y, std::sin(t) * k.y, -k.z))}; }, col, m); };
            ring(r, .02f, r, .20f, RUBBER, MatParams()); ring(r, .20f, r - .03f, .225f, RUBBER, MatParams()); ring(r - .03f, .225f, r * .62f, .225f, RUBBER, MatParams());
            ring(r * .62f, .225f, r * .58f, .17f, STEEL, CHROMED); ring(r * .58f, .17f, 0.f, .19f, rgb(0x2a2d31), GLOSS);
            plate(sill + .15f, false);
        } else if (tailIs("crown")) {
            if (is("suv")) { band(out.trim, E - c - .28f, E, sill, sill + .14f, .014f, rgb(0x1f2124), MatParams()); strip(out.trim, E - c + .10f, E, .16f, .185f, .012f, CHROME, CHROMED); plate(brow(E) - .30f, false); }
            else { diffuser(c - .22f, .10f); strip(out.trim, E - c + .40f, E, .070f, .086f, .009f, CHROME, CHROMED); plate(.62f, false); }
            for (float x : {c - .30f}) pipe(x, sill + .050f, .045f);
        } else if (tailIs("pony")) {
            strip(out.trim, E - c - .18f, E, .035f, .205f, .005f, BLACK, GLOSS);
            diffuser(c - .14f, .14f); plate(sill + .30f, false);
            for (float x : {c - .26f, c - .38f}) pipe(x, sill + .055f, .045f);
        } else if (tailIs("smile")) { band(out.trim, E - c + .20f, E, sill, sill + .09f, .008f, rgb(0x1f2124), MatParams()); plate(sill + .34f, false); pipe(c - .30f, sill + .02f, .028f); }
        else if (tailIs("work")) {
            band(out.trim, E - c - .20f, E, sill, sill + (is("pickup") ? .20f : .14f), is("pickup") ? .045f : .014f, rgb(0x1f2124), MatParams());
            if (is("pickup")) { strip(out.trim, E - c + .18f, E, .10f, .17f, .006f, rgb(0x1a1b1d), GLOSS); seam(E - c + .16f, .70f, E, .70f); plate(sill + .12f, false); }
            else { strip(out.trim, E - c + .14f, E, .070f, .115f, .008f, rgb(0x1a1b1d), GLOSS); plate(brow(E) - .22f, false); }
        } else if (tailIs("mid")) {
            strip(out.trim, E - c - .06f, E, .030f, .145f, .0035f, BLACK, GLOSS);
            diffuser(c - .06f, .20f); plate(.46f, false);
            for (float x : {.07f, .20f}) pipe(x, .36f, .044f);
            for (int i = 0; i < 4; i++) { float z = lerpf(ringR + .12f, -L * .5f + .30f, i / 3.f); if (!lowDetail) pod(out.trim, vec3(0, topAt(z) + .050f, z), vec3(W * .27f, .010f, .040f), BLACK, GLOSS, .3f, 1); } // slats over the engine
        } else if (tailIs("pixel")) {
            strip(out.trim, 0 + E - c + .30f, E, .045f, .190f, .0035f, rgb(0x15171a), GLOSS);
            band(out.trim, E - c - .16f, E, sill, sill + .16f, .012f, rgb(0x2a2c30), MatParams()); plate(sill + .30f, false);
        } else if (tailIs("nordic")) { diffuser(c - .18f, .11f); plate(brow(E) - .30f, false); strip(out.trim, E - .26f, E, .150f, .164f, .009f, CHROME, CHROMED); }
        else if (tailIs("stately") || tailIs("brougham") || tailIs("tower") || tailIs("boxer")) {
            if (tailIs("stately")) { strip(out.trim, E - c + .50f, E, .060f, .165f, .0050f, rgb(0x7a1410), GLOSS); band(out.trim, E - c - .30f, E, sill + .20f, sill + .216f, .012f, CHROME, CHROMED); }
            if (tailIs("brougham")) band(out.trim, E - c - .28f, E, sill + .10f, sill + .205f, .016f, CHROME, CHROMED);
            plate(tailIs("stately") ? sill + .115f : tailIs("tower") ? brow(E) - .20f : sill + .33f, false); pipe(c - .32f, sill + .015f, .032f);
        } else if (tailIs("frame")) {
            strip(out.trim, E - c + .41f, E, .072f, .086f, .009f, CHROME, CHROMED); diffuser(c - .16f, .12f); plate(form("avant") ? brow(E) - .24f : sill + .30f, false); for (float x : {c - .30f, c - .42f}) pipe(x, sill + .050f, .038f);
        } else if (tailIs("twin")) { band(out.trim, E - c - .20f, E, sill, sill + .17f, .012f, rgb(0x202225), MatParams()); plate(sill + .28f, false); }
        else return false;
        return true;
    }
    void faceExtras() {
        const float roofTop = Y(s.roof) - .004f;
        if (face("hex") && form("hatch")) { // roof wing, and a vent in the bonnet
            float z = s.zc1 * L * .5f - .06f, x = W * .5f - s.roofIn - .02f;
            pod(out.paint, vec3(0, roofTop - .050f, z - .06f), vec3(x - .04f, .018f, .150f), WHITE, GLOSS, .3f, 1, glm::mat3_cast(glm::angleAxis(-.06f, vec3(1, 0, 0))), 16);
            for (float sx : {1.f, -1.f}) box(out.trim, vec3(sx * (x - .04f), roofTop - .075f, z - .06f), vec3(.010f, .035f, .125f), BLACK, GLOSS);
        }
        if (face("hex") && !lowDetail) for (float sx : {.42f}) { float z = L * .5f * .72f; pod(out.trim, vec3(sx * W * .5f, topAt(z) + .038f, z), vec3(.11f, .012f, .035f), BLACK, GLOSS, .4f); }
        if (face("boxer") && !d.clad) { // it breathes through the bonnet
            const float z = L * .5f * .60f, y = topAt(z) + .045f;
            pod(out.paint, vec3(0, y + .010f, z - .06f), vec3(.235f, .055f, .190f), WHITE, GLOSS, .45f, 1); pod(out.trim, vec3(0, y + .014f, z + .105f), vec3(.200f, .030f, .030f), BLACK, MatParams(), .35f, 1);
        }
        if (face("brougham") && !lowDetail) { band(out.trim, atZ(L * .42f), atZ(-L * .44f), .60f, .622f, .008f, CHROME, CHROMED); }
        if (form("station")) { // the roof steps up behind the front seats
            const float z0 = s.zc1 * L * .5f + .06f, z1 = lerpf(s.za1, s.zc1, .34f) * L * .5f, zc = (z0 + z1) * .5f, x = W * .5f - s.roofIn - .10f;
            pod(out.paint, vec3(0, roofTop + .035f, zc), vec3(x, .070f, (z1 - z0) * .5f), WHITE, GLOSS, .18f, 1, mat3(1.f), 16);
        }
        if (form("mid")) { // lip along the tail, big intakes behind the doors
            float z = -L * .5f + .11f;
            tagged(CarPart::Wing, false, [&] { pod(out.trim, vec3(0, topAt(z) + .045f, z), vec3(W * .42f, .012f, .080f), BLACK, GLOSS, .3f, 1, glm::mat3_cast(glm::angleAxis(.12f, vec3(1, 0, 0))), 16); });
            float a = atZ(-d.wheelbase * .5f + d.wheelRadius + .30f);
            if (!lowDetail) lay(out.trim, {a - .02f, .36f}, {a + .06f, .40f}, {a + .05f, .74f}, {a - .10f, .66f}, .006f, BLACK, MatParams());
        }
        if (face("round") && !lowDetail) { // hinges
            for (float y : {.62f, .90f}) pod(out.trim, skin(atZ(doorF + .03f), Y(y), .010f).p, vec3(.014f, .028f, .040f), BLACK, GLOSS, .5f);
        }
    }
