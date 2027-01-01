// scpicut_test.cpp - one command line whose answers pass CFG_SCPI_OUT: the real net/Scpi.cpp (feed, step, unit, run, put).
// Each SYST:CAP? answers the same text. Asked four times on one line, the answer must hold it four times, or the error queue
// must say that it was cut. Build: as rst_trig_test (FORCE:UNRESOLVED, only this way through Scpi.cpp is called).
#include <stdio.h>
#include <string.h>
#include <string>
#include "../src/net/Scpi.cpp"

static std::string ask(Scpi::Session &s, const char *line)
{
    Scpi::feed(s, (const uint8_t *)line, (uint32_t)strlen(line), false);
    for (int i = 0; i < 100 && s.next && !s.ready; i++) step(s);
    std::string a(s.out, s.outN);
    Scpi::taken(s);
    return a;
}

int main()
{
    static Scpi::Session s;
    memset((void *)&s, 0, sizeof(s));
    int bad = 0;
    std::string one = ask(s, "SYST:CAP?\n");
    one.pop_back();
    printf("one answer: %u characters, errors %u\n", (unsigned)one.size(), (unsigned)s.errN);
    for (int n = 2; n <= 6; n++) {
        std::string line, want;
        for (int i = 0; i < n; i++) { line += i ? ";SYST:CAP?" : "SYST:CAP?"; want += (i ? ";" : "") + one; }
        line += "\n"; want += "\n";
        s.errN = 0u;
        const std::string got = ask(s, line.c_str());
        const bool whole = got == want, told = s.errN != 0u;
        printf("%d on one line: wanted %u characters, got %u, %s, error queue %u%s\n", n, (unsigned)want.size(), (unsigned)got.size(),
               whole ? "whole" : "CUT", (unsigned)s.errN, whole || told ? "" : "  <-- cut and nothing said");
        if (!whole && !told) bad++;
        if (!whole && !got.empty() && got.back() != '\n') { printf("   and it does not end in a newline\n"); bad++; }
    }
    printf(bad ? "FAIL %d\n" : "PASS\n", bad);
    return bad ? 1 : 0;
}
