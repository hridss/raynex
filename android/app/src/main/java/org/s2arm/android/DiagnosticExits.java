// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
package org.s2arm.android;

/**
 * #528 item 15: the system's record of how this app's processes ended (ApplicationExitInfo, API 30+)
 * uses ApplicationExitInfo.REASON_* codes; LastSession maps them to what the notice can say.
 */
final class DiagnosticExits {
    static final int MAX_RECORDS = 16;
    // ApplicationExitInfo.REASON_* in value order (android-36 android.jar: UNKNOWN 0 … PACKAGE_UPDATED 16).
    private static final String[] REASONS = {
        "unknown", "exit_self", "signaled", "low_memory", "crash", "crash_native", "anr", "initialization_failure",
        "permission_change", "excessive_resource_usage", "user_requested", "user_stopped", "dependency_died", "other",
        "freezer", "package_state_change", "package_updated"};

    private DiagnosticExits() {}

    static String reason(int code) {
        return code >= 0 && code < REASONS.length ? REASONS[code] : "reason_" + code;
    }
}
