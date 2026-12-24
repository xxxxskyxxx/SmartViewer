# Smart Viewer 2.1.2

**한국어** · [English](README_en.md)

<p align="center"><img src="docs/img/overview.jpg" alt="이미지 · 3D 모델 · 3ds Max 파일 · 투명 PNG를 함께 띄운 화면"><br><sub>이미지 · 3D 모델(OBJ · STL) · 3ds Max 파일 · 투명 PNG를 한 번에 열어 자동 정렬한 실제 화면. 창 틀 없이 바탕화면 위에 그림만 떠 있습니다.</sub></p>


프레임 없는 투명 이미지 · 동영상 · AI/PDF · 3D 뷰어 (Windows 10 / 11, x64)

- **도움말**: [docs/HELP.md](docs/HELP.md) — 설치부터 단축키, 자주 묻는 질문까지
- **내려받기**: [Releases](https://github.com/xxxxskyxxx/SmartViewer/releases)에서 `SmartViewer_<버전>.zip`(설치 파일 + 사용설명서 PDF)
- **이번 버전에서 바뀐 것**: [docs/RELEASE_NOTES_v2.1.2.md](docs/RELEASE_NOTES_v2.1.2.md) · 전체 기록은 [docs/CHANGELOG.md](docs/CHANGELOG.md)

<p align="center"><img src="docs/img/multi_view.jpg" alt="이미지 여덟 장을 모아 본 화면"><br><sub>이미지 여덟 장을 한 번에 연 화면. 크기와 비율이 달라도 줄마다 높이를 맞춰 빈틈없이 놓입니다.</sub></p>

<p align="center"><img src="docs/img/model_views.jpg" alt="3D 모델 보기 세 가지"><br><sub>같은 OBJ 모델을 돌려 본 화면. 왼쪽부터 스튜디오 배경, <code>W</code> 와이어프레임 함께 보기, <code>B</code> 투명 배경.</sub></p>

## 설치
`SmartViewer_Setup_2.1.2.exe` 실행 → 이미지 형식 목록 확인 → **기본 뷰어로 쓸지 선택** → 설치.
관리자 권한 없이 현재 사용자에게 설치됩니다 (`%LOCALAPPDATA%\Programs\Smart Viewer`).

> 서명되지 않은 프로그램이라 SmartScreen 경고가 뜨면 **추가 정보 → 실행**을 누르세요.
> Windows 10/11은 앱이 기본 앱을 몰래 바꾸지 못하게 막기 때문에, 설치 마지막 화면에서 열리는
> Windows 설정의 **기본값 설정** 버튼을 한 번 눌러 확정합니다.

## 기능
| 기능 | 방법 |
|---|---|
| 여러 장 모아 보기 | 탐색기에서 여러 장 선택 → Enter / 오른쪽 클릭 → 보내기 → Smart Viewer / 폴더 오른쪽 클릭 → "Smart Viewer로 폴더 이미지 모아 보기" |
| 이미지 추가 | 열린 이미지 위로 파일·폴더를 끌어다 놓기, Ctrl+O |
| 자동 정렬 | 추가할 때 자동 (끄기 가능), `A` 키 |
| 같은 폴더 넘겨 보기 | ← / → (PgUp/PgDn, 마우스 뒤로/앞으로 버튼, **Ctrl+휠** — 위로 돌리면 이전, 아래로 돌리면 다음, 한 칸에 한 장), Home/End = 첫/마지막. 이름순(탐색기와 같은 정렬), 끝에서 처음으로 순환, 다음 이미지 미리 읽기. 위치(3/27) 표시 |
| 전체 화면 | Shift+F (또는 F11, Alt+Enter) — 모니터 전체를 검은 배경으로, 비율을 유지한 채 화면을 가득 채움(작은 이미지·영상도 확대, 더블클릭 100%↔맞춤), 휠 확대·드래그 이동·←/→ 넘기기 그대로. Esc/Shift+F로 원래 위치·크기로 복귀 |
| 여러 이미지 함께 | **Shift+휠** = 보이는 모든 이미지를 전체 묶음의 중심 기준으로 함께 확대/축소 (Ctrl++ / Ctrl+− 도 동일). **Shift+휠 버튼 드래그** = 모든 이미지를 함께 옮겨 두기 (휠 버튼 드래그만 = 그 이미지만) |
| 크기 유지 정렬 | Ctrl+Shift+V 수직 / Ctrl+Shift+H 수평 / Ctrl+Shift+G 그리드 — Shift+휠로 맞춘 크기 그대로 위치만 정렬 (화면 순서 유지) |
| 지금 배치대로 정렬 (2.1.2) | Ctrl+Shift+Alt+X — 손으로 옮기고 크기를 바꿔 둔 배치(줄 · 칸 · 큰 그림 옆에 작은 그림 쌓기)와 크기는 그대로 두고, 겹침을 풀고 간격과 줄만 가지런히 맞춤 |
| 위치 이동 | 드래그 (Ctrl+드래그 = 모든 이미지 함께), Ctrl+방향키 1px / Ctrl+Shift 10px |
| 투명 배경 | 이미지 바깥은 완전히 투명 — PNG의 투명 부분도 바탕화면이 보임 |
| 항상 위 | 기본 켜짐, `T` 키로 전환 |
| 다시 앞으로 (작업 표시줄) | 이미지가 열려 있으면 작업 표시줄에 Smart Viewer 아이콘이 생김. **클릭** = 다른 창 뒤에 묻힌 이미지 전부 맨 앞으로. **오른쪽 클릭** = 모든 이미지 앞으로 / 항상 위에 표시 켜기(또는 끄기) / 자동 정렬 / 이미지 열기 / 모두 닫기. **마우스 올리기** = 이미지 배치 미리보기 + [앞으로][항상 위][정렬] 버튼. 어디서든 **Ctrl+Alt+Space** = 모든 이미지 앞으로 |
| 크기 | 휠(커서 기준 확대/축소, 최대 3200%). 화면보다 커지면 창은 화면에 고정되고 그 안에서 확대·축소, 드래그로 이동. 25~300%, 화면에 맞춤, 더블클릭 100%↔맞춤 |
| 회전 | `R` 오른쪽 90°, `L` 왼쪽 90°, 180°, `H`/`V` 반전 |
| 형식 변환 | PNG · JPG · BMP · TIFF · GIF · ICO(16~256 멀티 사이즈), 크기 지정 저장 (Ctrl+E) |
| 붙여넣기 | 웹에서 이미지를 복사(오른쪽 클릭 → 이미지 복사)한 뒤 Smart Viewer 창에서 **Ctrl+V**. 어디서든 **Ctrl+Shift+Alt+V** — Smart Viewer가 꺼져 있어도 실행되며 바로 띄움(설치 옵션, 시작 메뉴 바로가기 단축키). 바탕 화면·폴더 빈 곳 오른쪽 클릭 → "Smart Viewer로 클립보드 이미지 붙여넣기". PNG 투명 유지, 탐색기에서 복사한 파일도 가능. 붙여넣은 이미지는 `%APPDATA%\SmartViewer\Pasted`에 PNG로 보관(Ctrl+E로 원하는 곳에 저장) |
| 인쇄 | Ctrl+P / 오른쪽 버튼 → 인쇄하기. 오른쪽에 용지 미리보기. 한 장이면 **용지에 맞춤** 또는 **크기 지정(너비·높이 mm, 비율 유지)**, 여러 장이면 **화면 배치 그대로 한 장에** 또는 **이미지마다 한 장씩**. 프린터·용지 설정, 방향(자동/세로/가로), 여백, 매수. 투명 부분은 흰색으로, AI·PDF는 인쇄 해상도로 다시 그려 선명하게 |
| 용량 줄이기 | Ctrl+Q — 픽셀 크기 그대로 압축률만 조절. JPG 품질 / PNG 8비트 색상 수 / PNG 무손실. 슬라이더를 움직이면 예상 용량·감소율 즉시 표시, 단계별 용량 막대표, 이미지 창에서 압축된 화질 실시간 미리보기 |
| 동영상 | MP4 · M4V · MOV · WMV · AVI (MKV·WebM 제외). 클릭/Space 재생·일시정지, 하단 막대로 위치 이동, Shift+←/→ 5초, `,` `.` 프레임, ↑/↓ 볼륨, M 소리, `[` `]` 속도, 반복 재생 기본. 여러 개를 띄우면 마지막으로 클릭한 영상만 소리. 현재 장면을 PNG/JPG로 저장 |
| AI · PDF | 일러스트레이터(.ai, PDF 호환 저장)·PDF 보기. 확대 시 해당 배율로 다시 그려 항상 선명. ←/→ 페이지(아트보드)→다음 파일 (확대 배율 유지, 새 페이지 맨 위부터), B 배경 투명↔흰색, Ctrl+E로 원하는 해상도 PNG 저장 |
| 3D 파일 미리보기 | **3ds Max(.max)·Blender(.blend)·SketchUp(.skp)**: 파일에 저장된 썸네일을 보여 주고, 오른쪽 아래 검은 배지에 버전(예: 3ds Max 2027) 표시. .max는 **[3ds Max로 열기]** 버튼 — 파일 버전과 같은(없으면 더 새로운) 3ds Max를 찾아 실행. 썸네일이 없으면 빈 판 + "썸네일 없음" |
| 3D 모델 보기 | **FBX·OBJ·GLB·glTF·STL**을 실제 3D로: 드래그로 돌려 보기, 휠 확대, 더블클릭 처음 시점, W 와이어프레임, B 투명↔스튜디오 배경, 앞/옆/위 보기. 재질 색·기본 텍스처 표시. 저장·인쇄는 현재 시점으로 |
| 자막 | 동영상과 같은 폴더의 같은 이름 자막(.smi·.srt·.vtt·.ass, movie.ko.srt 등 한국어 우선)을 자동으로 불러옴. 메뉴 → 자막: 보기/끄기(S 키), 불러오기, 싱크 ±0.5초. 자막 파일을 영상 위에 끌어다 놓아도 됨. UTF-8·UTF-16·CP949 자동 인식 |
| 투명도 | Alt+휠, 메뉴 100/90/75/50/30% |
| 세션 | Ctrl+S 저장 / Ctrl+L 불러오기 / 최근 세션 / 종료 시 마지막 세션 자동 저장. `.svs` 더블클릭으로 바로 복원 |
| 업데이트 (2.1.2) | 하루에 한 번 새 버전을 확인해 알려 주고, 메뉴 → 업데이트 → 새 버전 설치로 받아 설치합니다. 묻지 않고 설치하지 않으며, 받은 파일은 SHA-256이 맞을 때만 실행합니다. 메뉴에서 끌 수 있습니다 |
| 받은 파일 보호 (2.1.1) | 3D 모델 안의 텍스처 경로나 세션 안의 파일이 **다른 서버**(`\\서버\...`)를 가리키면 열지 않거나 먼저 묻습니다. 규격에 어긋난 glTF는 열지 않습니다 |
| 이름 바꾸기 | F2 / 메뉴 — 한 장이면 입력한 이름 그대로, 여러 장이면 `이름001`, `이름002`… (화면 순서, 확장자 유지, 미리보기, 이름 충돌 시 중단·되돌리기) |
| 언어 | 오른쪽 버튼·트레이 메뉴 맨 위에서 한국어 / English 선택 (저장됨) |
| 기타 | Ctrl+C 복사(투명 PNG 포함), 파일 위치 열기, Esc 닫기, F1 도움말 |

모든 옵션과 **단축키 안내**는 이미지 위 **마우스 오른쪽 버튼** 메뉴(어두운 회색 테마, Windows 10 1809+/11)와 작업 표시줄 트레이 아이콘 메뉴에 있습니다.

### 지원 형식
JPG, PNG, BMP, GIF(첫 프레임), TIFF, ICO, WEBP, HEIC/HEIF, AVIF, JXR, DDS 등. Windows Imaging Component가 읽을 수 있는 형식은 모두 열립니다.
HEIC는 Microsoft Store의 *HEIF 이미지 확장*, AVIF는 *AV1 Video Extension*이 설치되어 있어야 열립니다. 휴대폰 사진의 EXIF 회전 정보도 자동으로 반영합니다.

### 데이터 위치
`%APPDATA%\SmartViewer\` — `settings.ini`, `last.svs`(마지막 세션), `Sessions\*.svs`

## 개발자용

개발을 이어서 하려면 **`docs/HANDOFF.md`**(구조·빌드·테스트·릴리스·주의사항)와 `docs/CHANGELOG.md`(버전별 변경·요청 기록)를 보세요.

Windows에서 Visual Studio(C++ 데스크톱 개발)와 Python 3로 빌드합니다. 설치 파일을 만들려면 NSIS 3이 더 필요합니다(`makensis`가 PATH에 있거나 `tools\nsis\`에 무설치본).

```bat
scripts\build_msvc.bat                                               :: → build\msvc\SmartViewer.exe
scripts\test_msvc.bat                                                :: 썸네일 · 자막 · 3D 테스트
powershell -ExecutionPolicy Bypass -File scripts\build_release.ps1   :: → dist\SmartViewer_<버전>.zip
```

2.1.0까지 쓰던 리눅스 MinGW 크로스 빌드(`scripts/build_release.sh`, `tests/run_tests.sh`)도 남아 있지만, 2.1.1부터는 돌려 보지 않았습니다.

### 구조
- `src/main.cpp` — 창·메뉴·자동 정렬(최적 행 분할 justified layout)·세션·단일 인스턴스(IPC 묶음 열기)·트레이
- `src/image.cpp` — WIC 디코딩/EXIF 방향/회전·반전/고품질 스케일/인코딩(ICO 포함)
- `src/dialog.cpp` — 크기·형식 지정 저장 대화상자
- `src/vector.cpp` — AI/PDF 렌더링 (PDFium, pdfium.dll은 필요할 때만 로드)
- `third_party/ufbx` — ufbx (MIT), `third_party/cgltf` — cgltf (MIT)
- `third_party/pdfium` — PDFium 빌드 8193 (bblanchon/pdfium-binaries, 라이선스는 licenses 폴더)
- `src/video.cpp` — 동영상 재생 (Media Foundation Media Engine 프레임 서버 모드 + D3D11 하드웨어 디코딩, mfplat는 필요할 때만 로드)
- `src/compress.cpp` — 용량 줄이기(압축률 조절·용량 미리 계산·화질 미리보기, 백그라운드 스레드)
- `src/thumb3d.cpp`, `thumb3d_core.h` — .max(OLE 썸네일·버전)·.blend·.skp 미리보기, 3ds Max 찾아 열기
- `src/model3d.cpp`, `model3d.h` — FBX/OBJ(ufbx)·glTF/GLB(cgltf)·STL 로더와 멀티스레드 소프트웨어 렌더러
- `src/subtitle.cpp`, `subtitle_core.h` — SAMI/SRT/VTT/ASS 자막 파싱·인코딩 판별·자동 찾기
- `src/print.cpp` — 인쇄(프린터·용지 설정, 실시간 용지 미리보기, 맞춤/mm 크기, 여러 장 구성 또는 한 장씩)
- `src/lang.cpp` — 한국어 / English UI 문구 표 (`tools/i18n/gen_lang.py`가 `en.py`에서 생성)
- `src/json.cpp` — 세션(.svs, JSON) 읽기/쓰기
- `src/update.cpp` · `src/update_core.h` — 업데이트 확인(GitHub 최신 릴리스)과 설치 파일 내려받기 · SHA-256 확인
- `installer/SmartViewer.nsi` — 설치 프로그램 (형식 선택·기본 뷰어 질문 페이지, 연결 등록, 제거)
- `icon/SmartViewer_icon_source.png` — 아이콘 원본 (고양이 + 돋보기)

---
Made by 하늘이고싶다 · joycg@naver.com
