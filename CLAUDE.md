# Smart Viewer — AI 코딩 도우미용 작업 규칙

먼저 `docs/HANDOFF.md`를 읽으세요 (구조·빌드·릴리스·주의사항).

## 대화
- 사용자는 한국어로 대화합니다. 답변·UI 문구·문서는 한국어로, 코드 주석은 영어로.
- 보고는 짧게, 결과를 먼저, **확인한 것과 확인하지 못한 것**을 나눠서 적습니다.
- 2026-12-23부터 개발은 이 Windows PC(`E:\000_smartviewer`)에서 합니다. 고친 뒤에는 exe를 실제로 띄워 확인할 수 있습니다 — 아래 "실행해서 확인".

## 빌드·테스트 (Windows, Visual Studio)
- exe: `scripts\build_msvc.bat` → `build\msvc\SmartViewer.exe` (옆에 `pdfium.dll`도 복사)
- 테스트: `scripts\test_msvc.bat` (플랫폼 무관 코드: 썸네일·자막·3D) → `== ALL TESTS OK`
- 전체 배포: `powershell -ExecutionPolicy Bypass -File scripts\build_release.ps1` → `dist\SmartViewer_<버전>.zip`
- 번역 생성: `python tools\i18n\gen_lang.py` (이 PC에서 `python3`은 동작하지 않는 Store 바로가기)
- NSIS는 `tools\nsis\`의 무설치본을 씁니다(git에 넣지 않음). 없으면 NSIS 3.x 압축본을 거기에 풉니다.
- 경고 없이 빌드되는 상태를 유지합니다 (MSVC `/W3`).
- 리눅스/WSL용 `src/build.sh` · `scripts/build_release.sh` · `tests/run_tests.sh`(MinGW)는 그대로 두었지만 **이 PC에는 MinGW·WSL이 없어 돌려 보지 못합니다.** 소스에 MSVC 전용 문법을 넣지 않습니다.

## 실행해서 확인
- 이 PC에는 사용자가 쓰는 설치본(`%LOCALAPPDATA%\Programs\Smart Viewer`)이 있고, 설정·마지막 세션은 `%APPDATA%\SmartViewer\`에 있습니다. 시험 실행은 이 파일들을 바꾸므로 **먼저 복사해 두고 끝나면 되돌립니다.**
- 단일 인스턴스라서 Smart Viewer가 이미 떠 있으면 새 exe는 파일만 넘기고 끝납니다 → 시험 전에 떠 있는지 확인(사용자가 띄운 것은 닫지 않고 물어봅니다).
- 닫기: `SmartViewer.exe /closeall`. 창 클래스는 `SmartViewerImageWnd`.
- 설치 파일을 실행하면 사용자의 설치본이 바뀝니다. 허락 없이 실행하지 않습니다.

## 반드시 지킬 것
- 화면에 보이는 한국어 문자열은 `T(L"...")`로 감싸고, `tools/i18n/en.py`에 영어를 추가한 뒤 `python tools\i18n\gen_lang.py` (빠진 번역이 있으면 실패). `src/lang.cpp`는 직접 고치지 않습니다.
- 메뉴 ID는 main.cpp `enum`의 `ID_LAST_SEQUENTIAL` 앞에 추가 (최근 세션 300~, 재생 속도 400~ 범위와 겹치면 `static_assert`가 막음).
- 새 단축키는 기존 키와 겹치지 않는지 `case 'X':` 를 검색해서 확인하고, 단축키 표(`kMouseKeys`/`kKeyboardKeys`)와 사용설명서에도 넣습니다.
- 버전을 올릴 때: `src/common.h`, `src/res.rc`, `installer/SmartViewer.nsi`, `README.md`, 사용설명서 PDF, `docs/CHANGELOG.md`.
- 배포물은 설치 파일 + 사용설명서 PDF 두 개만.
- 새 파일 형식을 열게 하면: 확장자 판별 함수(`IsImageExt`/`IsVideoExt`/`IsVectorExt` 등), 열기 대화상자 필터, 설치 스크립트(`RegAs` + 필요하면 `RegCtx`, `UnReg`), README·설명서.
- 새 소스 파일을 추가하면 `scripts\build_msvc.bat`와 `src/build.sh` 두 곳의 파일 목록에 넣습니다.
- 소스 파일은 UTF-8(BOM 없음) · LF 줄 끝입니다.
