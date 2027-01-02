package org.legacyunbound.game;

/**
 * An invite link's room code (docs/online.md, "Invite links"): the same rule
 * as include/gdl_invite.h's gdl_invite_parse, checked against the same cases
 * (tools/scripts/test_android_invite.py). Nothing else of a link is ever
 * used.
 */
final class Invite {
    static final String LETTERS = "ABCDEFGHJKMNPQRSTUVWXYZ23456789";
    private static final String HEAD = "legacy-unbound://join/";

    private Invite() {
    }

    /** The code when url is exactly legacy-unbound://join/CODE, with at most
     * one "/" after, in either case; else null. */
    static String code(String url) {
        if (url == null || !url.regionMatches(true, 0, HEAD, 0, HEAD.length()))
            return null;
        String rest = url.substring(HEAD.length());
        if (rest.length() == 7 && rest.charAt(6) == '/')
            rest = rest.substring(0, 6);
        if (rest.length() != 6)
            return null;
        StringBuilder code = new StringBuilder(6);
        for (int i = 0; i < 6; i++) {
            char c = rest.charAt(i);
            if (c >= 'a' && c <= 'z')
                c = (char) (c - 'a' + 'A');
            if (LETTERS.indexOf(c) < 0)
                return null;
            code.append(c);
        }
        return code.toString();
    }
}
