package com.sunjaycy.goldeneye;

import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertTrue;

import org.junit.Test;

public class LogShareProviderTest {
    @Test
    public void onlyASharedBundlesNameIsServed() {
        assertTrue(LogShareProvider.isSharedBundleName("grishenko-20261225-130000-shared.zip"));
    }

    @Test
    public void nothingElseInTheAppIsServed() {
        String[] refused = {
            null, "", ".", "..", "../ge.log", "ge.log", "ge.toml",
            "grishenko-20261225-130000-played.zip",       // a kept bundle, not one made to share
            "grishenko-20261225-130000-shared.zip.tmp",   // half written
            "grishenko-20261225-130000-shared.zip/..",
            "x/grishenko-20261225-130000-shared.zip",
            "grishenko-2026-shared.zip",
            "grishenko-20261225-130000-shared.zipx",
            "Grishenko-20261225-130000-shared.zip",
        };
        for (String name : refused) {
            assertFalse(String.valueOf(name), LogShareProvider.isSharedBundleName(name));
        }
    }
}
