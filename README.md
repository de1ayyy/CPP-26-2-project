# 터독터독 (ter.doc): 서버 콘솔에서 쓰는 장애 보고서 워드프로세서

터독터독은 GUI와 네트워크가 없는 서버 콘솔에서 장애 보고서를 쓰는 터미널 워드프로세서입니다. 프로그램 안에
**한글 두벌식 입력기**가 있어 운영체제 한글 입력기 없이 한글을 쓰고, 키를 누를 때마다 입력 기록을 디스크에
내려 강제 종료된 뒤에도 쓰던 글을 **복구**합니다. 저장할 때마다 버전을 남기고 **해시 체인**으로 고친 흔적을
검사하며, 명령 실행 결과와 로그 구간을 시각·해시와 함께 문서에 붙입니다. **오프라인 AI 도우미**는 지난 보고서에서
비슷한 장애를 찾고, 장애 유형을 분류하고, 로그를 요약하고, 지난 보고서의 조치 문장을 출처와 검증 상태를 붙여
골라 줍니다. 모든 기능을 C++17 표준 라이브러리와 운영체제 API만으로 직접 구현해, 실행 파일 하나가 macOS,
Linux, Windows에서 네트워크와 GPU 없이 동작합니다.

**[보고서](Reports)** · **[소스](Sources/src)** · **[테스트](Sources/tests)** ·
**[예시 데이터](Sources/data)** · **[빌드·테스트 자동화](.github/workflows/build.yml)**

---

## 시연 영상

Windows PC의 명령 프롬프트에서 미리 빌드한 `bin\terdoc.exe`로 장애 보고서 하나를 쓰는 1분 17초 영상입니다.
영상 파일은 [Reports/demo](Reports/demo/terdoc_demo_windows.mp4)에도 있습니다.

https://github.com/user-attachments/assets/a8ffda91-b8ca-4eca-a397-8521933ac246

| 시각 | 한 일 | 볼 것 |
| --- | --- | --- |
| 0:00 | `bin\terdoc.exe C:\terdoc\reports\new.tdoc`로 새 문서를 엶 | 상태 표시줄의 키 안내와 한/영 상태 |
| 0:03 | **Ctrl+T** 보고서 양식 | 일시는 지금 시각, 장비는 이 PC 이름으로 채워짐 |
| 0:04 | 제목과 장비 칸에 `web-03 디스크 가득 참`을 씀 | 한글 입력 |
| 0:20 | 유형과 영향 칸을 씀 | 상태 표시줄의 유형 추정이 `미정: 디스크 27%·네트워크 24%`에서 `디스크 99%`로 바뀜 |
| 0:46 | **Ctrl+L** 비슷한 장애 찾기 | 지난 보고서 3개와 점수. **Enter**로 r01의 문단을 출처와 함께 인용 |
| 0:54 | **Ctrl+W**, `#data/logs/web-03.log` | 로그 1,200줄을 묶음 6개로 줄인 `[로그 요약]` 기록과 해시 |
| 1:09 | **Ctrl+N** 조치 초안 | 지난 보고서의 조치 문장 3개와 출처, 관련도. **Enter**로 한 문장을 넣음 |
| 1:13 | **Ctrl+S**, 다시 **Ctrl+S**, **Ctrl+O** | 저장할 때마다 남긴 버전 2개(시각, 글자 수, 해시) |

영상에 없는 변조 검사, 강제 종료 후 복구, 편집기 밖 명령은 아래 [둘러보기](#둘러보기)에서 따라 할 수 있습니다.

---

## 둘러보기

미리 빌드한 실행 파일(`bin/terdoc`은 macOS, `bin\terdoc.exe`는 Windows)로 빌드 없이 따라 할 수 있습니다.
Linux이거나 직접 빌드했다면 아래의 `./bin/terdoc`을 `./build/terdoc`으로 바꿉니다([직접 빌드](#직접-빌드해서-실행하기)).
Windows에서는 `./bin/terdoc`을 `bin\terdoc.exe`로 바꿉니다. 아래 명령은 모두 `Sources` 폴더에서 실행합니다. 예시 보고서를 고치지 않도록, 편집기로 보고서를 쓰는 단계는 보고서를 복사한 폴더에서 합니다.

```sh
cp -r data/reports /tmp/reports
```

Windows에서는 명령 프롬프트(cmd)에서 `xcopy /E /I data\reports %TEMP%\reports`로 복사하고, 아래의 `/tmp/reports`를 `%TEMP%\reports`로 바꿉니다.

| 순서 | 실행 | 하는 일 | 볼 것 |
| --- | --- | --- | --- |
| 1. 한글 입력 | `./bin/terdoc /tmp/reports/새보고서.tdoc` | 키보드가 영문 상태여도 `dkssud`를 치면 **안녕**이 됩니다. **Ctrl+K**로 한/영을 바꿉니다 | 상태 표시줄의 [한글]/[영문], 쪽 번호, 글자 수, 줄·칸 |
| 2. 보고서 양식 | 같은 편집기에서 **Ctrl+T** | 제목, 일시, 장비, 유형, 영향과 증상·원인·조치·재발 방지 칸을 넣습니다. 일시는 지금 시각, 장비는 이 컴퓨터 이름으로 채웁니다 | 증상 칸 아래에 증상을 한 줄 씁니다 (예: 디스크가 가득 차서 로그를 못 씀) |
| 3. 비슷한 장애 찾기 | 증상 줄에서 **Ctrl+L** | 지난 보고서에서 비슷한 문단 3개를 TF-IDF 코사인(보고서 점수는 문단 점수의 합)으로 찾습니다 | **Enter**로 고른 문단이 출처와 함께 들어갑니다 |
| 4. 로그 요약 | **Ctrl+W**를 누르고 `#data/logs/web-03.log` 입력 | 가상 로그 1,200줄을 묶어 새로 나온 묶음, 급증한 묶음, 오류 묶음을 기록으로 넣습니다 | `[로그 요약]` 기록과 머리 줄의 해시 |
| 5. 조치 초안 | **Ctrl+N** | 증상, 로그 요약, 유형으로 지난 보고서의 조치 문장 3개를 고릅니다 | 문장마다 `(출처: r01_disk_log_full.tdoc 4번 문단, 버전 없음)`과 관련도. **Enter**로 넣습니다 |
| 6. 버전 남기기 | **Ctrl+S**, 몇 글자 고치고 다시 **Ctrl+S**, **Ctrl+O** | 저장할 때마다 `새보고서.tdoc.versions` 폴더에 버전을 남깁니다 | 버전 목록(번호, 시각, 글자 수, 해시). **Enter**로 그 버전으로 되돌립니다 |
| 7. 변조 검사 | **Ctrl+Q**로 끝낸 뒤 `./bin/terdoc --verify /tmp/reports/새보고서.tdoc` | 버전 목록의 해시 체인과 문서 안의 기록 해시를 다시 구합니다 | 기록 한 줄을 다른 편집기로 고친 뒤 다시 실행하면 바뀐 줄을 알려 줍니다 |
| 8. 강제 종료 후 복구 | 다시 열어 글을 몇 자 치고, 저장하지 않은 채 다른 터미널에서 `pkill terdoc` | 키 입력 기록(`.journal`)이 디스크에 남아 있습니다 | 다시 열면 "강제 종료 전 입력 n개를 복구함"과 쓰던 글 |
| 9. 근거 검증 | `./bin/terdoc /tmp/reports/r01_disk_log_full.tdoc`에서 **Ctrl+S**, **Ctrl+Q**. 그 뒤 `echo "서버를 재부팅함." >> /tmp/reports/r01_disk_log_full.tdoc` | 저장한 뒤 고친 보고서는 근거로 쓰지 않습니다 | 새보고서에서 다시 **Ctrl+N**을 누르면 r01의 문장이 빠지고 "근거 1개는 뺐음"이 나옵니다 |
| 10. 내보내기 | 새보고서에서 글을 골라 **Ctrl+E**(굵게), 제목 줄에서 **Ctrl+D**(가운데), **Ctrl+P**(쪽 나누기)를 누르고 **Ctrl+S**, **Ctrl+Q**. 그 뒤 `./bin/terdoc --export /tmp/reports/새보고서.tdoc /tmp/reports/새보고서.html` | 본문의 `**`, `->` 같은 표시를 굵게, 정렬, 쪽으로 바꾼 HTML 파일 하나를 만듭니다 | 브라우저로 열면 서식이 보이고, 인쇄하면 쪽 나눔 자리에서 쪽이 나뉩니다. 맨 아래에 본문 SHA-256과 "n번 버전(…)과 같음, 해시 체인 맞음" |

편집기 밖에서 쓰는 명령입니다.

| 기능 | 명령 | 볼 것 |
| --- | --- | --- |
| 비슷한 장애 찾기 | `./bin/terdoc --search data/reports "로그가 쌓여서 디스크 공간이 없어요"` | 비슷한 보고서 3개와 보고서마다 가장 비슷한 문단. 끝에 `bm25`나 `tf`를 붙이면 점수 방법이 바뀝니다. `"ㄷㅅㅋ"`처럼 초성으로도 찾습니다 |
| 검색 평가 | `./bin/terdoc --search-eval data/reports data/queries.tsv` | 질의 40개로 토큰 나누기 2가지 × 점수 3가지(TF, TF-IDF, BM25) × 보고서 점수 2가지(문단 합, 가장 높은 문단)의 P@1, Recall@3, MRR과 5겹 교차 검증 |
| 유형 분류 학습 | `./bin/terdoc --train data/train.tsv data/test.tsv model.bin` | 학습에 쓰지 않은 60문장의 정확도, macro-F1, 혼동 행렬. 나이브 베이즈와 비교합니다 |
| 유형 분류 다시 평가 | `./bin/terdoc --train-eval data/train.tsv data/test.tsv` | 학습 데이터의 1/5을 검증용으로 떼어 에폭 수와 가중치 감쇠를 고르고, 252문장 5겹 교차 검증으로 나이브 베이즈와 비교합니다 |
| 유형 분류 | `./bin/terdoc --classify bin/model.bin "인증서 갱신을 깜빡함"` | 유형별 확률. 편집기 상태 표시줄의 유형도 이 모델로 정합니다 (위에서 새로 학습한 `model.bin`이 지금 폴더에 있으면 그것을 씀) |
| 로그 요약 | `./bin/terdoc --logs data/logs/web-03.log 1-600` | 평소 구간이라 "많음"만 나옵니다. 범위를 빼면 디스크가 차는 뒷부분까지 요약합니다 |
| 로그 묶음 평가 | `./bin/terdoc --log-eval data/loghub/*.csv` | Loghub 공개 표본 8개에서 단순 묶기와 Drain의 묶음 정확도, 요약 시간 |
| 조치 초안 | `./bin/terdoc --draft /tmp/reports /tmp/reports/새보고서.tdoc` | 편집기의 Ctrl+N과 같은 결과 |
| 조치 초안 평가 | `./bin/terdoc --draft-eval data/reports data/queries.tsv` | 점수 순과 MMR의 Hit@3, 고른 문장끼리 비슷한 정도, 일부러 고친 근거를 빼는지 |
| TXT 내보내기 | `./bin/terdoc --export data/reports/r01_disk_log_full.tdoc /tmp/r01.txt` | 서식 표시와 쪽 나눔 줄을 뺀 글. 원본과 줄 수가 같습니다. `.html`로 끝나는 이름을 주면 HTML로 내보냅니다 |
| 편집 성능과 메모리 | `./bin/terdoc --perf-eval data/reports` | 10MB 문서에 한 글자씩 1만 번 넣을 때 piece table과 단순 문자열의 시간, 1MB·10MB 문서에서 열기와 키 하나의 시간, 최대 메모리. 실제 실행 파일의 첫 화면 시간과 메모리는 `python3 tools/measure_editor.py build/terdoc <문서>`(macOS, Linux)로 잽니다 |
| 화면 전송량 | `./bin/terdoc --redraw-eval data/reports` | 한글 입력, 줄 나누기, 화면 넘기기 같은 상황 7가지에서 키 하나에 보내는 바이트(전체 다시 그리기, 1차, 2차)와 가상 터미널 검사 |

알아 둘 점:

- 예시 보고서와 로그는 이 프로젝트를 위해 만든 가상의 장애 기록입니다. 평가 수치는 이 데이터에서의 결과입니다.
- 장애 유형 분류 모델 `bin/model.bin`(학습 192문장, 0.5MB)을 함께 올렸습니다. 지금 폴더에 `model.bin`이 있으면 그것을, 없으면 실행 파일 옆의 것을 씁니다.
- 모든 키는 [키 목록](#키-목록)에 있고, `./bin/terdoc --help`도 같은 내용을 보여 줍니다.

---

## 직접 빌드해서 실행하기

외부 라이브러리가 없어 C++17 컴파일러와 make만 있으면 됩니다.

### 준비물

- macOS 또는 Linux: `g++` 또는 `clang++`, `make`
- Windows 10 이상: MSYS2 UCRT64의 `g++`와 `make`. make가 없으면 `build_windows.bat`으로 빌드합니다

### 1단계: 코드 받기

```sh
git clone https://github.com/de1ayyy/CPP-26-2-project.git
cd CPP-26-2-project/Sources
```

### 2단계: 빌드와 테스트

```sh
make          # build/terdoc, build/terdoc_tests
make test     # 자체 테스트 실행
```

Windows에서 `build_windows.bat`으로 빌드하면 결과는 `build\terdoc.exe`입니다. 한글이 깨지면 Windows Terminal에서 실행합니다.

### 3단계: 실행

```sh
./build/terdoc 문서.tdoc      # 문서를 열거나 새로 만듦
./build/terdoc --keys         # 키가 어떻게 읽히는지 확인 (Ctrl+Q로 끝냄)
```

### 미리 빌드한 실행 파일

`bin/terdoc`(macOS 11 이상, Apple Silicon과 Intel)과 `bin/terdoc.exe`(Windows 10 이상)는 빌드 없이 실행됩니다.
지금 버전은 0.4.0(12/17)이고, `./bin/terdoc --version`으로 확인합니다. `bin/model.bin`은 `--train`으로 만든 분류 모델입니다.
브라우저로 내려받은 macOS 실행 파일이 열리지 않으면 `xattr -d com.apple.quarantine bin/terdoc`을 한 번 실행합니다.

---

## 키 목록

| 키 | 동작 |
| --- | --- |
| **Ctrl+S** / **Ctrl+Q** | 저장 / 끝내기. 저장하지 않았으면 Ctrl+Q를 한 번 더 누릅니다. 본문이 바뀌었으면 저장할 때 버전을 남깁니다 |
| **Ctrl+K** | 한/영 전환 |
| 방향키, Home/End, PgUp/PgDn, Ctrl+Home/End | 커서 이동 |
| **Shift+방향키**, **Ctrl+B** / **Ctrl+A** | 블록 선택 / 전체 선택 |
| **Ctrl+C** / **Ctrl+X** / **Ctrl+V** | 복사 / 잘라내기 / 붙여넣기 |
| **Ctrl+Z** / **Ctrl+Y** | 되돌리기 / 다시 실행 |
| **Ctrl+F**, **Ctrl+G** | 찾기(Enter·↓ 다음, ↑ 이전, Esc 끝), 다음 찾기 |
| **Ctrl+R** | 바꾸기. Tab으로 칸을 바꾸고, Enter는 바꾸고 다음, Ctrl+A는 모두 바꾸기 |
| **Ctrl+E** / **Ctrl+U** | 선택한 글을 굵게 / 밑줄. 본문에는 `**굵게**`, `__밑줄__`로 저장합니다 |
| **Ctrl+D** | 문단 정렬을 왼쪽 → 가운데(`->글<-`) → 오른쪽(`->글->`)으로 바꿉니다 |
| **Ctrl+P** | 쪽 나누기. `--- 쪽 나눔 ---` 줄을 넣습니다 |
| **Ctrl+T** | 장애 보고서 양식. 양식이 이미 있으면 유형 칸만 다시 채웁니다 |
| **Ctrl+O** | 버전 목록. ↑↓로 고르고 Enter로 되돌립니다. 해시가 맞지 않는 버전에는 `[파일이 바뀜]` 같은 표시를 붙이고 되돌리지 않습니다 |
| **Ctrl+W** | 명령 기록. 명령을 실행한 결과, `@파일 시작-끝`은 로그 구간, `#파일 [시작-끝]`은 로그 요약을 시각·해시와 함께 넣습니다. 한 기록은 200줄까지입니다 |
| **Ctrl+L** | 지금 문단과 비슷한 지난 기록 3개. Enter로 출처와 함께 넣습니다 |
| **Ctrl+N** | 조치 초안. 지난 보고서의 조치 문장 3개를 출처, 버전, 검증 상태와 함께 넣습니다 |

양식, 인용, 기록, 조치 초안 넣기와 모두 바꾸기, 버전 되돌리기는 Ctrl+Z 한 번에 취소됩니다.

---

## 저장소 구조

| 경로 | 내용 |
| --- | --- |
| `Reports` | 제안서, 진척 보고서 1·2, 최종 보고서 (PDF)와 시연 영상 |
| `Sources/Makefile` | `make`, `make test`, `make asan`, `make odr` |
| `Sources/src/main.cpp` | 프로그램 시작점과 명령줄 옵션 |
| `Sources/src/terminal` | macOS·Linux(termios)와 Windows 콘솔 입출력, 키 해석, 바뀐 칸만 보내는 화면, 검사용 가상 터미널 |
| `Sources/src/text` | UTF-8 변환과 글자 폭(한글 2칸) |
| `Sources/src/input` | 한글 두벌식 조합기 |
| `Sources/src/edit` | 편집기, piece table 버퍼, 되돌리기 명령, 찾기·바꾸기, 서식, TXT·HTML 내보내기, 보고서 양식, 입력 기록 재생, 화면 전송량과 성능 측정 |
| `Sources/src/file` | 문서 저장, 입력 기록, SHA-256, 버전 저장소와 해시 체인, 명령·로그 기록 |
| `Sources/src/ai` | 토큰 나누기, 검색 색인(TF, TF-IDF, BM25), DNN과 나이브 베이즈, 평가 지표, Drain 로그 파서, 로그 요약, 조치 초안, AI 명령 |
| `Sources/tests` | 자체 테스트 러너와 테스트 (`*_test.cpp`) |
| `Sources/tools` | 실제 편집기를 가상 터미널에서 실행해 첫 화면 시간과 최대 메모리를 재는 스크립트 |
| `Sources/data/reports` | 예시 장애 보고서 24개 (유형 6개 × 4) |
| `Sources/data/queries.tsv` | 검색과 조치 초안 평가 질의 40개와 정답 파일 |
| `Sources/data/train.tsv`, `test.tsv` | 유형 분류 학습 192문장, 평가 60문장 (학습에 쓰지 않음) |
| `Sources/data/logs/web-03.log` | 로그 요약 시연용 가상 로그 1,200줄 (700줄 뒤에 디스크가 가득 참) |
| `Sources/data/loghub` | Loghub 공개 표본 8개 (각 2,000줄과 정답 템플릿) |
| `Sources/bin` | 미리 빌드한 실행 파일 |
| `.github/workflows/build.yml` | push마다 Ubuntu, macOS, Windows에서 빌드와 테스트, Ubuntu에서 AddressSanitizer |

## 동작 방식

| 기능 | 하는 일 | 코드 |
| --- | --- | --- |
| 화면 | 앞 화면을 기억해 두었다가 달라진 칸만 보냅니다. 줄 가운데가 넓어지거나 좁아지면 칸 끼워 넣기·지우기(ICH, DCH)를, 줄들이 위아래로 밀렸으면 스크롤 영역과 밀기(DECSTBM, SU, SD)를 쓰고, 방법마다 만든 출력 중 가장 짧은 것을 보냅니다. 한글은 2칸으로 셉니다 | `terminal/screen.cpp`, `text/utf8.cpp` |
| 한글 입력 | 영문 키를 두벌식 자모로 바꾸고, 초성·중성·받침 상태를 따라 음절을 조합합니다. 겹받침, 받침 이동, 자모 단위 지우기를 합니다 | `input/hangul_composer.cpp` |
| 편집 | piece table에 원본과 덧붙인 글을 따로 두고 조각 목록만 바꿉니다. 모든 변경은 명령 객체라 되돌릴 수 있습니다 | `edit/piece_table.cpp`, `edit/edit_command.cpp` |
| 복구 | 키 입력을 기록 파일에 바로 내리고, 다시 열 때 저장 뒤의 입력을 재생합니다 | `file/input_journal.cpp`, `edit/journal_replay.cpp` |
| 버전과 변조 검사 | 저장할 때마다 버전 파일과 목록 줄을 남기고, 줄마다 앞 줄의 체인 값을 넣은 SHA-256을 붙입니다. `--verify`는 처음 끊긴 곳을 찾습니다 | `file/version_store.cpp`, `file/sha256.cpp` |
| 명령·로그 기록 | 명령 결과나 로그 구간을 실행 시각, 명령과 함께 넣고 SHA-256을 머리 줄에 적습니다 | `file/command_record.cpp` |
| 비슷한 장애 찾기 | 보고서를 문단으로 나눠 음절 2-gram으로 역색인을 만들고 TF-IDF 코사인으로 점수를 매긴 뒤, 보고서마다 문단 점수를 더해 순위를 정합니다. 질의 40개 5겹 교차 검증으로 고른 방법이며 P@1은 0.950입니다. 초성 질의도 찾습니다 | `ai/tokenizer.cpp`, `ai/search_index.cpp` |
| 유형 분류 | 해싱 특징(2048) → 32 → ReLU → 6 → Softmax DNN을 역전파로 학습합니다. 가장 높은 확률이 0.5 미만이면 후보 2개를 보여 줍니다 | `ai/neural_net.cpp`, `ai/text_classifier.cpp`, `ai/type_guesser.cpp` |
| 로그 요약 | 숫자가 든 토큰을 `<*>`로 가리고 Drain 방식의 고정 깊이 트리로 줄을 묶은 뒤, 구간 앞뒤를 비교해 새로 나옴·급증·오류를 고릅니다 | `ai/log_parser.cpp`, `ai/log_summary.cpp` |
| 내보내기 | 서식 표시의 짝을 찾는 편집기와 같은 함수(`StyleMap`)로 표시 글자를 빼거나 `<b>`, `<u>`, 정렬, 쪽(`<section>`, 인쇄 때 `break-before: page`)으로 바꿉니다. HTML에는 본문 SHA-256과 같은 본문의 버전을 적어 `--verify` 목록과 맞춰 볼 수 있습니다 | `edit/text_export.cpp`, `edit/text_format.cpp` |
| 조치 초안 | 증상, 로그 요약, 유형으로 질의를 만들고 BM25로 보고서 5개를 고른 뒤, 조치 칸 문장 중 MMR(λ=0.7)로 겹치지 않는 3개를 고릅니다. 문장을 새로 만들지 않으며, 근거 보고서의 마지막 버전 해시가 지금 파일과 다르면 뺍니다 | `ai/action_draft.cpp`, `ai/report_assistant.cpp` |

## 테스트

```sh
make test                                 # 전체 테스트 (273개)
./build/terdoc_tests SearchIndex          # 이름에 SearchIndex가 들어간 테스트만
./build/terdoc_tests --verbose Tokenizer  # 통과한 확인도 식, 기대값, 실제값을 모두 출력
make asan                                 # AddressSanitizer로 메모리 오류 검사
make odr                                  # 같은 이름을 파일마다 다르게 정의했는지 검사 (GCC)
```

`--verbose` 출력 예:

```
[ RUN      ] Tokenizer.SplitsHangulIntoSyllableBigrams
    [통과] Tokenize("디스크가 가득 참")
        기대값: {"디스", "스크", "크가", "가득", "참"}
        실제값: {"디스", "스크", "크가", "가득", "참"}
[       OK ] Tokenizer.SplitsHangulIntoSyllableBigrams
```

| 테스트 묶음 | 개수 | 확인하는 것 |
| --- | --- | --- |
| Utf8, DisplayWidth | 11 | UTF-8 변환(큰 문서를 바로 u32string으로 풀기 포함), 한글 2칸 폭 |
| KeyDecoder | 16 | 방향키·Ctrl 조합·UTF-8 글자 해석, 터미널마다 다른 시퀀스, 깨진 시퀀스 |
| Terminal | 4 | 가짜 터미널로 키 읽기(나뉘어 온 바이트, ESC 뒤 기다리기), 출력 모으기, 화면 속성 |
| HangulComposer | 8 | 두벌식 조합, 겹받침, 받침 이동, 자모 지우기 |
| PieceTable | 8 | 넣기·지우기, 조각 이어 붙이기, 변경 기록 |
| CursorMotion, Screen | 15 | 커서 이동, 바뀐 줄만 다시 그리기, 바뀐 칸만 보내기와 속성 다시 켜기, 칸 끼워 넣기·지우기, 화면 밀기, 무작위 편집 500번이 전체 다시 그리기와 같은 화면인지 |
| VirtualTerminal | 5 | 검사용 가상 터미널: 폭 2칸 글자와 속성, 줄 끝 칸의 커서, 스크롤 영역, 칸 끼워 넣기·지우기, 모르는 제어 세기 |
| RedrawEval | 3 | 전송량 측정(전체 > 1차 > 2차), 예시 보고서로 명령 전체 실행, 명령 오류 |
| Editor | 42 | 키 입력부터 화면까지: 블록, 되돌리기, 찾기·바꾸기, 서식, 쪽 나누기, 버전, 명령 기록, 비슷한 기록 창, 조치 초안 창 |
| EditCommand | 7 | 되돌리기 명령 객체 |
| DocumentFile, InputJournal, JournalWriter, JournalReplay | 19 | 저장·열기, 입력 기록, 강제 종료 후 복구 |
| Sha256 | 2 | SHA-256 표준 테스트 벡터(FIPS 180-2), 나눠 넣기 |
| VersionStore | 6 | 버전 남기기, 지난 버전 읽기와 해시 확인, 해시 체인과 변조 위치 검사 |
| CommandRecord | 8 | 명령·로그 구간 입력 해석, 200줄 제한, 기록 해시, 바뀐 기록 찾기 |
| TextSearch | 6 | 찾기 다음·이전·개수 |
| TextFormat | 9 | 굵게·밑줄 표시, 문단 정렬, 쪽 나눔 줄, 표시를 뺀 글자 수 |
| PerfEval | 4 | 측정 문서 만들기, piece table과 문자열의 결과가 같은지, 편집기 키 측정, 명령 오류 |
| TextExport | 8 | 확장자로 형식 고르기, TXT의 글자 수·줄 수(무작위 문서 300개), HTML 태그 짝과 특수 문자, 쪽 나누기, 제목, 버전 표시, 원본 덮어쓰기 막기 |
| ReportTemplate | 5 | 보고서 양식, 시각 형식, 장비 이름, 유형 칸 |
| Tokenizer | 9 | 음절 2-gram, 영문 소문자, 초성, 토큰을 하나씩 넘겨도 같은 결과 |
| SearchIndex | 12 | 문단 나누기, 역색인, TF·TF-IDF(수업 예제 값), BM25, 보고서 점수(문단 합), 초성 검색 |
| Metrics | 3 | P@k, Recall@k, 역순위, 정확도, F1, 혼동 행렬 |
| NeuralNet | 9 | Softmax, Dense, ReLU, He 초기화, 역전파 기울기 검사, XOR 학습, 가중치 감쇠, 저장 |
| TextClassifier | 7 | 데이터 읽기, 해싱 특징, 나이브 베이즈, DNN 학습·저장 |
| ReportAssistant | 3 | 지금 문서를 뺀 검색, 인용 글과 출처 |
| TypeGuesser | 5 | 상태 표시줄 유형(0.5 미만이면 후보 2개, 0.49 경계, 유형이 하나뿐일 때), 모델 읽기 |
| AiCommands | 11 | 명령줄 AI 명령의 출력, 명령마다 틀린 인자와 없는 파일 |
| LogParser | 9 | 숫자 가리기, Drain 묶기, 묶는 기준 0.5 경계, 묶음 정확도, CSV 읽기 |
| LogSummary | 5 | 새로 나옴·급증·많음, 급증 기준, 오류 낱말, 요약 기록의 해시 |
| ActionDraft | 7 | 문장 나누기, 보고서 칸 읽기, 질의, MMR과 점수 순, 근거 검증 4가지 상태, 바뀐 근거 빼기 |
| Random | 4 | 운영체제마다 같은 난수(mt19937, 정규분포, 섞기) |
| TestRunner | 3 | 테스트 도구 자체 |

GitHub Actions가 push마다 Ubuntu, macOS, Windows에서 빌드와 테스트를 실행하고, Ubuntu에서 AddressSanitizer 검사를 합니다.

## 데이터와 출처

`Sources/data`의 보고서, 문장, `logs/web-03.log`는 이 프로젝트를 위해 직접 만든 가상의 장애 기록입니다(실제 회사
기록이 아님). 보고서는 유형 6개(디스크, 메모리, 네트워크, DB, 인증, 배포)마다 4개이고, r13~r24는 비슷한 장애가
다시 난 경우입니다. 양이 작아 평가 수치는 이 데이터에서의 결과이며, 다른 데이터에서 같은 수치가 나온다는 뜻은
아닙니다.

`data/loghub`의 표는 Loghub(<https://github.com/logpai/loghub>)의 `*_2k.log_structured.csv`를 그대로 받은 것이며,
Loghub 라이선스(`data/loghub/LICENSE_LOGHUB.txt`)에 따라 출처를 밝힙니다. Jieming Zhu, Shilin He, Pinjia He,
Jinyang Liu, Michael R. Lyu. Loghub: A Large Collection of System Log Datasets for AI-driven Log Analytics.
In ISSRE, 2023.
