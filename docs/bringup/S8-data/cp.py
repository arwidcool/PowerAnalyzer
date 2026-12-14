import sys
p = sys.argv[1]
s = open(p, 'rb').read().decode('latin-1')
def rep(a, b):
    global s
    if "\r\n" in s:
        a = a.replace("\n", "\r\n"); b = b.replace("\n", "\r\n")
    assert s.count(a) == 1, a
    s = s.replace(a, b)
rep("""volatile bool     s_held  = false;   /* mid hold: cleared by the EXTI handler too */""",
"""volatile ChargePump::Hold s_hold = ChargePump::Hold::None;   /* chatter hold: the EXTI handler clears Mid */""")
rep("""                  s_held ? ", held mid (chatter)" : "");""",
"""                  s_hold == ChargePump::Hold::Mid    ? ", held mid (chatter)"
                  : s_hold == ChargePump::Hold::High ? ", held high (chatter)"
                                                     : "");""")
rep("""    if (!on && s_held) {
        holdMid(false);   /* pump off clears the mid hold */
    }""",
"""    if (!on && s_hold != Hold::None) {
        holdMid(false);   /* pump off clears the chatter hold */
        holdHigh(false);
    }""")
rep("""    s_held = false;   /* any range set clears the mid hold: first, so the EXTI handler leaves the pins alone */""",
"""    s_hold = Hold::None;   /* any range set clears the hold: first, so the EXTI handler leaves the pins alone */""")
rep("""    if (!on) {
        digitalWrite(PIN_MCU_OVERWRITE_MOS, s_range == Range::Auto ? LOW : HIGH);   /* comparators back first */
        s_held = false;""",
"""    if (!on) {
        if (s_hold == Hold::High) {
            return false;   /* not ours: holdHigh(false) releases it */
        }
        digitalWrite(PIN_MCU_OVERWRITE_MOS, s_range == Range::Auto ? LOW : HIGH);   /* comparators back first */
        s_hold = Hold::None;""")
rep("""    if (s_range != Range::Auto) {
        return false;   /* a range the user selected wins */
    }
    digitalWrite(PIN_MOS_CTR1, HIGH);   /* mid: 2 R bypass off, 200 R bypass on, then hand them over */
    digitalWrite(PIN_MOS_CTR2, LOW);
    s_held = true;
    digitalWrite(PIN_MCU_OVERWRITE_MOS, HIGH);
    if (!s_held) {""",
"""    if (s_range != Range::Auto || s_hold == Hold::High) {
        return false;   /* a range the user selected wins; a high hold wins */
    }
    digitalWrite(PIN_MOS_CTR1, HIGH);   /* mid: 2 R bypass off, 200 R bypass on, then hand them over */
    digitalWrite(PIN_MOS_CTR2, LOW);
    s_hold = Hold::Mid;
    digitalWrite(PIN_MCU_OVERWRITE_MOS, HIGH);
    if (s_hold != Hold::Mid) {""")
rep("""bool ChargePump::held() { return s_held; }

void ChargePump::releaseHoldIsr()
{
    if (s_held && s_range == Range::Auto) {
        digitalWrite(PIN_MCU_OVERWRITE_MOS, LOW);   /* one BCR write: the comparators decide again */
        s_held = false;
    }
}""",
"""bool ChargePump::held() { return s_hold == Hold::Mid; }

bool ChargePump::holdHigh(bool on)
{
    if (!on) {
        if (s_hold != Hold::High) {
            return false;
        }
        digitalWrite(PIN_MCU_OVERWRITE_MOS, s_range == Range::Auto ? LOW : HIGH);   /* comparators back first */
        s_hold = Hold::None;
        if (s_range == Range::Auto) {
            digitalWrite(PIN_MOS_CTR1, LOW);   /* controls back to the auto levels */
            digitalWrite(PIN_MOS_CTR2, LOW);
        }
        return false;
    }
    if (s_range != Range::Auto) {
        return false;   /* a range the user selected wins */
    }
    s_hold = Hold::High;   /* first: the EXTI handler only releases a mid hold, so it leaves the pins alone now */
    digitalWrite(PIN_MOS_CTR1, LOW);   /* high: both bypasses on, then hand them over (from mid: straight to high) */
    digitalWrite(PIN_MOS_CTR2, LOW);
    digitalWrite(PIN_MCU_OVERWRITE_MOS, HIGH);
    return true;
}

bool ChargePump::heldHigh() { return s_hold == Hold::High; }

void ChargePump::releaseHoldIsr()
{
    if (s_hold == Hold::Mid && s_range == Range::Auto) {
        digitalWrite(PIN_MCU_OVERWRITE_MOS, LOW);   /* one BCR write: the comparators decide again */
        s_hold = Hold::None;
    }
}""")
rep("""    const bool heldA  = s_held;
    const bool forced = digitalRead(PIN_MCU_OVERWRITE_MOS) != 0;
    const bool heldB  = s_held;   /* changed in between = released by the EXTI handler: skip the level check */
    const bool want   = s_range != Range::Auto || heldA;""",
"""    const Hold heldA  = s_hold;
    const bool forced = digitalRead(PIN_MCU_OVERWRITE_MOS) != 0;
    const Hold heldB  = s_hold;   /* changed in between = released by the EXTI handler: skip the level check */
    const bool want   = s_range != Range::Auto || heldA != Hold::None;""")
rep("""             heldB ? ", held mid" : "");""",
"""             heldB == Hold::Mid ? ", held mid" : heldB == Hold::High ? ", held high" : "");""")
open(p, 'wb').write(s.encode('latin-1'))
