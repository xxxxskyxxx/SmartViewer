# Smart Viewer — 개발 인계 문서

현재 버전 **2.1.2** (2026-12-24) · 만든이 하늘이고싶다 (joycg@naver.com)

Windows용 테두리 없는 이미지 뷰어입니다. 이미지 밖은 투명하고, 여러 장을 바탕 화면 위에 띄워 정렬하고, 동영상·AI/PDF·3D 파일까지 같은 방식으로 봅니다. 사용자 기능 설명은 `README.md`와 `docs/SmartViewer_사용설명서.pdf`에 있습니다. 이 문서는 **코드를 이어서 고칠 사람**을 위한 것입니다.

> **2026-12-23부터 개발은 Windows PC(`E:\000_smartviewer`)에서 Visual Studio(MSVC)로 합니다** — 2장의 "Windows (지금 쓰는 방법)". 이날 MSVC로 경고 없이 빌드했고, 테스트 3개 통과, exe를 띄워 PNG · .max 썸네일(버전 배지 · [3ds Max로 열기] 버튼) · PDF가 보이는 것, 설치 파일과 배포 zip이 만들어지는 것까지 확인했습니다. 그 밖의 항목은 아래 경고와 6장 그대로입니다.

> ⚠️ **가장 중요한 사실:** 2.1.0까지의 개발은 리눅스에서 MinGW로 크로스 컴파일하며 진행했고, **실제 Windows에서 실행해 본 적이 없습니다** (Wine도 이 환경에서 동작하지 않았음). 플랫폼과 무관한 로직(배치·확대 수식, 썸네일·3D·자막 파서, 렌더러)은 리눅스 테스트로 확인했지만, 창·메뉴·작업 표시줄·클립보드·인쇄·설치 파일은 **사용자가 실제 PC에서 써 보고 알려 준 것**만 검증된 상태입니다. 맨 아래 "Windows에서 먼저 확인할 것"부터 보세요.

---

## 1. 폴더 구조

```
SmartViewer/
├─ src/                     C++17 / Win32 소스 (아래 3장)
│  └─ build.sh              exe 빌드 (MinGW 크로스 컴파일)
├─ third_party/
│  ├─ pdfium/               PDFium 빌드 8193 (bblanchon/pdfium-binaries) — 헤더 + pdfium.dll + 라이선스
│  ├─ ufbx/                 FBX/OBJ 로더 (MIT, 단일 파일)
│  └─ cgltf/                glTF/GLB 로더 (MIT, 단일 헤더)
├─ installer/               NSIS 설치 스크립트, 배너 그림, 아이콘, 라이선스 모음
├─ icon/                    앱 아이콘 (.ico, 원본 PNG)
├─ docs/
│  ├─ HANDOFF.md            이 문서
│  ├─ CHANGELOG.md          버전별 변경 내역과 사용자 요청 기록
│  └─ SmartViewer_사용설명서.pdf   사용설명서 (설치 파일에 들어감)
├─ tests/                   리눅스/맥에서 돌리는 테스트 (4장)
├─ tools/i18n/              영어 번역표 en.py → src/lang.cpp 생성기
├─ scripts/build_release.sh 번역 생성 → exe → 설치 파일 → 배포 zip 한 번에
├─ CLAUDE.md                AI 코딩 도우미(Claude Code 등)용 작업 규칙
└─ README.md                기능 요약 (사용자용)
```

## 2. 빌드

### Windows (지금 쓰는 방법 — Visual Studio)
```
scripts\build_msvc.bat                                            exe → build\msvc\SmartViewer.exe (+ pdfium.dll)
scripts\test_msvc.bat                                             테스트 3개 → build\tests\
powershell -ExecutionPolicy Bypass -File scripts\build_release.ps1   번역 → exe → 설치 파일 → dist\SmartViewer_<버전>.zip
```
- 필요한 것: Visual Studio(C++ 도구, `vswhere`로 찾음) · Python 3(`python`) · NSIS 3.x(`PATH` 또는 `tools\nsis\`의 무설치본 — git에 넣지 않음). 확인된 버전: Visual Studio 2026(MSVC 14.51), NSIS 3.13, Python 3.10.
- 옵션은 `/std:c++17 /utf-8 /O2 /MT /W3`, 링크는 `/MANIFEST:NO`(매니페스트는 `res.rc`가 넣으므로 링커가 또 넣으면 중복 오류). `ufbx.c`는 C로 한 번만 컴파일해 `build\msvc\ufbx.obj`를 다시 씁니다.
- 소스는 고치지 않고 그대로 빌드됩니다. 테스트만 손봤습니다(`fseeko` · `M_PI` · `/tmp` 경로). `tests/render_model.cpp`는 libpng가 필요해서 Windows에서는 빌드하지 않습니다.
- MSVC로 만든 exe(약 1.45MB)는 MinGW로 만든 공개 2.1.0 exe(약 1.55MB)와 바이트가 다릅니다. **공개한 2.1.0 설치 파일은 MinGW 빌드입니다.**

### 리눅스 / WSL (2.1.0까지 쓰던 방법 — 2026-12-23 이후로는 돌려 보지 않음)
```sh
sudo apt install g++-mingw-w64-x86-64-posix mingw-w64-tools nsis python3 zip
./scripts/build_release.sh          # → dist/SmartViewer_<버전>.zip (설치 파일 + 사용설명서)
sh src/build.sh                     # exe만 빠르게
```
- 컴파일러는 **posix 스레드 모델**이어야 합니다 (3D 렌더러가 `std::thread` 사용). 확인: `x86_64-w64-mingw32-g++ -v` → `Thread model: posix`. 확인된 버전: GCC 13-posix, NSIS 3.09.
- 정적 링크(`-static`)라 exe 하나로 동작하고, 옆에 `pdfium.dll`만 있으면 AI/PDF가 열립니다.
- `makensis`는 한글 파일명 때문에 `LANG=C.UTF-8`을 붙여야 합니다 (스크립트에 들어 있음).

### Windows에서 MinGW로 빌드하려면
MSYS2의 `mingw-w64-x86_64-gcc`(posix 스레드)와 NSIS를 설치하면 같은 `build.sh`가 거의 그대로 동작합니다. 도구 이름만 접두어 없이(`g++`, `windres`) 바꾸면 됩니다. 아직 해 보지 않았습니다.

## 3. 소스 구조

| 파일 | 줄 | 하는 일 |
|---|---|---|
| `main.cpp` | 4.2k | 앱 전체: 이미지 창(Item), 그리기, 마우스·키 입력, 메뉴, 배치, 세션, 단일 인스턴스, 트레이, 작업 표시줄, 붙여넣기, 3D·자막 UI 연결 |
| `common.h` | | 모든 모듈의 공용 선언 (Pixels, 모듈별 API), `APP_VERSION` |
| `image.cpp` | | WIC: 읽기(EXIF 회전 포함)·저장·변환·고품질 축소, `IsImageExt` |
| `video.cpp` | | Media Foundation **Media Engine** 프레임 서버 모드 (D3D11 하드웨어 디코딩, WIC 대체 경로). 인터페이스를 직접 선언(`SVMediaEngine`), mfplat.dll 동적 로드(KN 에디션 대비) |
| `vector.cpp` | | AI/PDF(PDFium 동적 로드) **와 3D 모델**을 같은 `VecDoc`로 다룸 — 보이는 영역만 해당 해상도로 다시 그림 |
| `model3d.cpp/.h` | | FBX/OBJ(ufbx)·glTF/GLB(cgltf)·STL 로더 + 멀티스레드 소프트웨어 래스터라이저 (플랫폼 무관) |
| `thumb3d.cpp`, `thumb3d_core.h` | | .max(OLE 복합 문서 → SummaryInformation 썸네일, WMF 안의 DIB)·.blend(TEST 블록)·.skp(PNG) 미리보기, 3ds Max 버전 읽기와 실행 |
| `subtitle.cpp`, `subtitle_core.h` | | SMI/SRT/VTT/ASS 파서(플랫폼 무관), 인코딩 판별(UTF-8/16/CP949), 같은 이름 자막 찾기 |
| `print.cpp` | | 인쇄 창(프린터·용지·방향·여백·매수, 실시간 미리보기), 한 장/여러 장 구성 |
| `compress.cpp` | | 용량 줄이기 창(JPG 품질/PNG 8비트/무손실, 미리보기·용량표, 작업 스레드) |
| `dialog.cpp` | | 크기·형식 지정 저장 창, `DpiOf` |
| `json.cpp` | | 세션(.svs) JSON 읽기/쓰기 |
| `update.cpp` · `update_core.h` | | 업데이트 확인과 설치 파일 내려받기(WinHTTP). `update_core.h`는 네트워크 없이 테스트하는 부분(버전 비교, GitHub 응답 읽기) |
| `lang.cpp` | | **생성 파일** — `tools/i18n/gen_lang.py`가 만듦. `T(L"한국어")` → 영어 |
| `res.rc`, `app.manifest` | | 아이콘(ID 1), 버전 정보, PerMonitorV2 DPI 매니페스트 |

### 3.1 핵심 개념

- **이미지 한 장 = 레이어드 창 하나.** `UpdateLayeredWindow`에 미리 곱한(premultiplied) BGRA를 넘깁니다. 알파 0은 1로 올려서 투명한 부분도 클릭되게 합니다. 창은 `WS_EX_TOOLWINDOW`(작업 표시줄에 안 뜸).
- **Item 구조체 (main.cpp 상단):** 파일 경로, 원본 픽셀(`base`), 회전/반전(`rot, fh, fv`), 배율(`scale`), 화면상 가상 위치·크기(`ix, iy, zw, zh`), 창이 화면보다 클 때 잘라 보여 주는 오프셋(`offX/offY, cropX/cropY`), 전체 화면 상태(`full, fullRc`), 동영상(`video`), 벡터/3D 문서(`vec`), 자막(`subs`) 등.
- **확대:** 휠 확대는 창 크기를 바꾸고, 화면보다 커지면 창은 작업 영역에 고정하고 안쪽 내용만 이동합니다(뷰포트). 큰 원본은 화면 해상도로 축소한 캐시를 두고, 조작이 멈추면 `TIMER_HQ`로 고품질로 다시 그립니다.
- **AI/PDF/3D:** 정해진 캔버스(PDF는 페이지 pt = px, 3D는 1280×960)의 **보이는 영역만** 지금 배율로 렌더링합니다. 조작 중엔 빠르게, 멈추면 고품질(3D는 2×2 슈퍼샘플링).
- **단일 인스턴스:** 뮤텍스 `Local\SmartViewer.SingleInstance.v1`. 두 번째 실행은 `WM_COPYDATA`로 경로를 첫 실행에 넘기고 종료합니다. 탐색기 다중 실행은 280ms 동안 모아 한 번에 엽니다(`TIMER_BATCH`).
  - 명령은 `#CMD:<이름>`으로 보냅니다: `front, topmost, arrange, open, closeall, paste`. 실행 인자는 `/front`처럼 씁니다(작업 표시줄 점프 목록, 시작 메뉴 단축키, 오른쪽 클릭 메뉴가 사용).
- **작업 표시줄:** 이미지 창이 작업 표시줄에 안 뜨므로, 보이지 않는 대리 창(`SmartViewerTaskbarWnd`)이 버튼을 갖습니다. 클릭 → 모든 이미지 앞으로, 미리보기 썸네일 + 버튼 3개(ITaskbarList3), 점프 목록(ICustomDestinationList). 전역 단축키 Ctrl+Alt+Space = 앞으로.
- **붙여넣기:** Ctrl+V(창 안), Ctrl+Shift+Alt+V(어디서든). 후자는 **시작 메뉴 바로가기에 지정한 단축키**라서 앱이 꺼져 있어도 Windows가 `SmartViewer.exe /paste`를 실행합니다. 붙여넣은 그림은 `%APPDATA%\SmartViewer\Pasted\paste_*.png`로 저장한 뒤 일반 파일처럼 엽니다.
- **메뉴 ID:** `enum : UINT`(main.cpp)에서 순서대로 붙습니다. 최근 세션(300~309)과 재생 속도(400~406) 범위와 **겹치면 안 됩니다.** 한 번 겹쳐서 "종료"가 안 되는 버그가 있었고, 지금은 `static_assert`가 막습니다. 새 메뉴 항목은 `ID_LAST_SEQUENTIAL` 앞에 넣으세요.
- **번역(i18n):** 화면에 보이는 한국어는 모두 `T(L"...")`로 감쌉니다. 단축키 표(`kMouseKeys`, `kKeyboardKeys`)의 두 열도 번역 대상입니다. 영어는 `tools/i18n/en.py`에 추가 → `python3 tools/i18n/gen_lang.py`가 `lang.cpp`를 다시 만들고, 빠진 번역이 있으면 실패합니다.
- **설정·세션 저장 위치:** `%APPDATA%\SmartViewer\` (settings.ini, last.svs, Sessions\, Pasted\).
- **다크 메뉴:** uxtheme 서수 함수 135/136/133 (Windows 10 1809 이상).

### 3.2 설치 파일 (installer/SmartViewer.nsi)
- 사용자 단위 설치(HKCU, 관리자 권한 불필요), MUI2 + nsDialogs 형식 선택 페이지.
- 확장자마다 **자기 ProgID**(`SmartViewer.jpg`, `SmartViewer.fbx` …)를 만들어 탐색기 "유형"에 "FBX 파일"처럼 보이게 합니다(2.0.1). 예전 공용 ProgID(`SmartViewer.Image/Video/Vector/Model`)는 Windows 설정에 남아 있을 수 있는 기본 앱 선택 때문에 지우지 않고 설명만 비워 둡니다.
- .max/.blend/.skp는 **기본 프로그램으로 등록하지 않습니다** — 더블클릭은 3ds Max 등이 그대로 열고, 오른쪽 클릭 "Smart Viewer로 미리보기"로만 엽니다.
- 기본 뷰어 선택 시 원래 연결을 `HKCU\Software\SmartViewer\Backup`에 보관하고 제거할 때 되돌립니다. Windows 10/11은 마지막 확정을 사용자가 설정 창에서 직접 해야 합니다(설치 끝에 설정 창을 열어 줌).
- 버전은 `!define APPVER`.

### 3.3 사용설명서
원본은 Claude Docs 문서입니다: https://claude.ai/artifact/TAEdBgK2UVshD4Ss6VnGw5 (작성자 계정에서 편집 → PDF로 내보내기 → `docs/SmartViewer_사용설명서.pdf` 교체). 다른 편집기로 옮길 경우 PDF를 기준으로 다시 만들면 됩니다.

## 4. 테스트

```sh
scripts\test_msvc.bat     # Windows (Visual Studio)
tests/run_tests.sh        # 리눅스/맥/WSL (g++)
```
- `test_thumbnails` — `tests/data/testvray.max`(3ds Max 2027, V-Ray 장면, 사용자가 준 실제 파일)에서 458×512 썸네일과 버전 29(=2027)를 읽는지, 합성 .blend(구형·5.0 헤더)를 읽는지.
- `test_subtitles` — SRT/VTT/SMI(한국어 클래스 선택)/ASS 파싱과 시간 조회.
- `test_model` — 조작한 glTF(짧은 버퍼 · 범위 밖 인덱스 · 지나치게 큰 개수)를 거부하는지, FBX/OBJ의 텍스처가 다른 서버를 가리킬 때 그 경로를 열지 않는지(2.1.1). 합성 STL을 읽고, 화면을 나눠 그린 결과가 한 번에 그린 결과와 같은지(확대 시 동작), 긴 출력의 띠 분할 렌더링.
- `render_model` — 아무 FBX/OBJ/GLB/STL을 PPM으로 그려 눈으로 확인하는 도구 (libpng 있으면 텍스처까지).
- `tests/legacy/*.cpp` — 초기에 main.cpp의 수식을 **복사해서** 검증했던 일회성 하네스입니다(배치·회전 16가지·뷰포트·묶음 확대·전체 화면 맞춤·페이지 넘김 배율 유지·읽는 순서). 지금 코드와 어긋났을 수 있으니 참고용입니다. 앞으로는 이런 수식을 main.cpp에서 플랫폼 무관 헤더로 분리해 테스트하는 게 좋습니다.

## 5. 릴리스 절차

1. 버전 올리기 — 네 곳: `src/common.h`(`APP_VERSION`), `src/res.rc`(`FILEVERSION`·`PRODUCTVERSION`의 `2,1,1,0`과 문자열 `"2.1.1"` 두 곳), `installer/SmartViewer.nsi`(`APPVER`), `README.md`.
2. 새 문자열이 있으면 `tools/i18n/en.py`에 영어 추가.
3. 사용설명서 수정 → PDF 교체 (설치 1단계의 설치 파일 이름도 새 버전으로).
4. `scripts\build_release.ps1`(Windows) 또는 `./scripts/build_release.sh`(리눅스) → `dist/SmartViewer_<버전>.zip`
5. 배포물은 **설치 파일 + 사용설명서 PDF 두 개만** (2.1.0부터, 사용자 요청).
6. `docs/CHANGELOG.md`에 기록.
   - **GitHub 릴리스에는 파일 두 개를 올립니다**: `dist/SmartViewer_<버전>.zip`과 `installer/SmartViewer_Setup_<버전>.exe`. 태그는 `v<버전>`, 초안 · 시험판 표시 없이. 프로그램의 업데이트 기능(2.1.2부터)은 최신 릴리스에서 이름이 정확히 `SmartViewer_Setup_<버전>.exe`인 파일을 찾아 받고, GitHub가 알려 주는 SHA-256과 맞춰 봅니다. exe가 없으면 사용자에게 내려받기 페이지만 열어 줍니다. 저장소 주소를 바꾸면 `src/update_core.h`의 주소 네 줄도 바꿔야 합니다.
   - 실제 GitHub로 하는 시험: `build\tests\test_update.exe net <빈 폴더>` (최신 릴리스 읽기, 2.1.1 zip 받기, 틀린 해시 거부).
7. 사용자 문서 갱신 — `README.md` · `README_en.md`(한국어 · 영어), `docs/HELP.md` · `docs/HELP_en.md`(도움말, 사용설명서 PDF와 같은 내용), `docs/RELEASE_NOTES_v<버전>.md`(설치 파일을 다시 만들면 SHA-256도 고침). 도움말 · README 그림(`docs/img/`)은 실제 화면을 찍은 것: `python tools\docshots\make_samples.py build\docshots\samples` → `powershell -ExecutionPolicy Bypass -File tools\docshots\shots.ps1`(모니터를 바탕 그림으로 덮고 찍음, 약 2분) → `build\docshots\raw`의 PNG를 줄여 `docs/img`에 JPG로 저장.

## 6. Windows에서 먼저 확인할 것

사용자가 실제로 써 보고 확인해 준 것: 기본 보기·여러 장·메뉴(1.x), 작업 표시줄 아이콘 메뉴 동작(1.8.1에서 고침), 3D 파일 유형 표시 문제(2.0.1에서 고침). **아래는 아직 실제 PC에서 확인되지 않았습니다.**

- [ ] 2.0.0 3D: .max 썸네일·버전 배지·[3ds Max로 열기](레지스트리 `HKLM\SOFTWARE\Autodesk\3dsMax\<버전>\Installdir` 탐색), FBX/OBJ/GLB/STL 회전·와이어프레임·텍스처
- [ ] 2.0.0 자막: 자동 불러오기, CP949 .smi, 테두리 글씨, 재생 막대와 겹침
- [ ] 2.0.1 설치: 탐색기 "유형"에 "FBX 파일" 등으로 표시되는지, 업그레이드 설치 후 기존 기본 앱 선택
- [ ] 2.1.0 붙여넣기: 크롬/엣지/파이어폭스 "이미지 복사" → Ctrl+V, 꺼진 상태에서 Ctrl+Shift+Alt+V(설치 직후 안 되면 로그아웃·로그인), 바탕 화면 오른쪽 클릭 메뉴
- [ ] 1.9.0 인쇄: 실제 프린터 / Microsoft Print to PDF, 여러 장 구성
- [ ] 고해상도(150%·200%) 모니터, 모니터 여러 대

## 7. 알려진 제한·결정 사항

- MKV/WebM은 제외(사용자 결정). 움직이는 GIF는 첫 프레임만.
- 압축 저장된 .blend, Draco 압축 glTF, Maya(.ma/.mb), Cinema 4D(.c4d), Rhino(.3dm)는 미지원.
- 3D 모델은 300만 삼각형까지만 표시, 텍스처는 1024px로 줄여 씀, 조명은 고정 스튜디오 조명(PBR 아님).
- 모두 닫기는 Ctrl+Shift+W (Shift+Esc 요청은 사용자가 철회).
- 붙여넣기 단축키 Ctrl+Shift+Alt+V는 포토샵 "안쪽에 붙여넣기", 일러스트 "모든 대지에 붙여넣기"보다 우선합니다(사용자 확인 후 결정). Ctrl+Shift+V는 창 안에서 "수직 정렬"이라 붙여넣기에 쓰지 않습니다.
- `Pasted` 폴더는 자동으로 비우지 않습니다.
- 코드 서명이 없어 설치 때 "Windows의 PC 보호" 경고가 뜹니다.

## 8. 다음에 할 만한 일 (백로그)

- **트레이 대기 모드**(Windows 시작 시 실행): 붙여넣기 단축키 반응을 즉시로, "이미지 복사 시 자동으로 띄우기" 옵션(기본 꺼짐). 2.1.0에서 보류.
- **설치 없는 단일 exe**: pdfium.dll을 리소스로 넣고 처음 실행 때 풀어 쓰기.
- main.cpp 분할(창/입력/메뉴/배치/세션)과 배치·확대 수식의 테스트 가능한 헤더 분리.
- 탐색기 썸네일 제공자(Explorer에서 .max/.fbx 썸네일), 움직이는 GIF/WebP 재생, 압축 .blend(zstd), 코드 서명.
