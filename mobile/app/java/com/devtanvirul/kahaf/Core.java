package com.devtanvirul.kahaf;

import java.nio.charset.StandardCharsets;

/** The way to the Rust library, which takes every decision. See core/src/lib.rs. */
final class Core {
    static {
        System.loadLibrary("kahaf");
    }

    private Core() {}

    private static native byte[] answer(byte[] question);

    /** Never null. An empty array is "no", also when something went wrong. */
    static String[] ask(String... parts) {
        for (String part : parts) if (part == null || part.indexOf('\0') >= 0) return new String[0];
        try {
            byte[] answer = answer(String.join("\0", parts).getBytes(StandardCharsets.UTF_8));
            if (answer == null || answer.length == 0) return new String[0];
            return new String(answer, StandardCharsets.UTF_8).split("\0", -1);
        } catch (RuntimeException e) {
            return new String[0];
        }
    }

    static boolean yes(String... parts) {
        String[] answer = ask(parts);
        return answer.length == 1 && answer[0].equals("yes");
    }

    /** The only part of an answer, or empty. */
    static String text(String... parts) {
        String[] answer = ask(parts);
        return answer.length == 1 ? answer[0] : "";
    }

    static String hex(byte[] bytes) {
        StringBuilder out = new StringBuilder(bytes.length * 2);
        for (byte b : bytes) out.append(Character.forDigit(b >> 4 & 15, 16)).append(Character.forDigit(b & 15, 16));
        return out.toString();
    }
}
