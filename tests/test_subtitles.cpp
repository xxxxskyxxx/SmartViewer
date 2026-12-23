// Native test for subtitle_core.h (SRT / VTT / SAMI / ASS parsing and lookup)
//   g++ -std=c++17 -O2 test_subtitles.cpp -o test_subtitles && ./test_subtitles
#include <clocale>
#include <cstdio>
#include "../src/subtitle_core.h"
using namespace subs;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

int main() {
    setlocale(LC_ALL, "C.UTF-8");
    auto srt = ParseSrtVtt(L"\xFEFF" L"1\r\n00:00:01,000 --> 00:00:03,500\r\n<i>안녕하세요</i>\r\n두 번째 줄\r\n\r\n2\r\n00:00:04,000 --> 00:00:05,000\r\n{\\an8}위쪽 &amp; 자막\r\n");
    CHECK(srt.size() == 2);
    CHECK(srt.size() == 2 && srt[0].text == L"안녕하세요\n두 번째 줄" && srt[0].t0 == 1.0 && srt[0].t1 == 3.5);
    CHECK(srt.size() == 2 && srt[1].text == L"위쪽 & 자막");

    auto vtt = ParseSrtVtt(L"WEBVTT\n\nNOTE x\n\nid1\n00:01.000 --> 00:02.500 align:start\nHello <b>world</b>\n");
    CHECK(vtt.size() == 1 && vtt[0].text == L"Hello world" && vtt[0].t1 == 2.5);

    auto smi = ParseSami(L"<SAMI><BODY>\n<SYNC Start=1000><P Class=KRCC>첫 자막<br>둘째 줄\n<SYNC Start=1000><P Class=ENCC>First\n"
                         L"<SYNC Start=2500><P Class=KRCC>&nbsp;\n<SYNC Start=3000><P Class=KRCC>다음 자막\n</BODY></SAMI>");
    CHECK(smi.size() == 2);  // Korean class chosen, English ignored
    CHECK(TextAt(smi, 1.5) == L"첫 자막\n둘째 줄");
    CHECK(TextAt(smi, 2.6).empty());
    CHECK(TextAt(smi, 3.5) == L"다음 자막");

    auto ass = ParseAss(L"[Events]\nDialogue: 0,0:00:01.00,0:00:02.50,Default,,0,0,0,,{\\i1}Hello, world{\\i0}\\Nline two\n"
                        L"Dialogue: 0,0:00:02.00,0:00:03.00,Default,,0,0,0,,Overlap\n");
    CHECK(ass.size() == 2 && ass[0].text == L"Hello, world\nline two");
    CHECK(TextAt(ass, 2.2) == L"Hello, world\nline two\nOverlap");  // both cues showing
    CHECK(TextAt(ass, 0.5).empty());
    CHECK(ParseTime(L"01:02:03,456") > 3723.455 && ParseTime(L"01:02:03,456") < 3723.457);
    printf(fails ? "\n%d FAILED\n" : "all subtitle tests passed\n", fails);
    return fails ? 1 : 0;
}
