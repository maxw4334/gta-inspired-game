package com.breakaway.game;

import org.libsdl.app.SDLActivity;

/** SDL is linked statically into libmain.so, so only that one library is loaded. */
public class BreakawayActivity extends SDLActivity {
    @Override
    protected String[] getLibraries() {
        return new String[] { "main" };
    }
}
