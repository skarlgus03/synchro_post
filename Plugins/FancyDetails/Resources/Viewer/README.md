# FancyDetails External Viewer

언리얼 에디터·Node·외부 CDN 없이 브라우저만으로 `FancyDetails` + `DataBridge` 산출물을 열람·비교·Diff·패치 생성할 수 있는 단일 정적 HTML 뷰어다.

## 번들 생성 (UE 5.9 헤드리스 Commandlet)

```powershell
& 'D:\epicgames\UE_5.9\Engine\Binaries\Win64\UnrealEditor-Cmd.exe' "<Project>.uproject" `
  -run=FancyDetailsBridgeExport `
  -Paths=/Game/SynchroPost `
  -OutDir="<출력 폴더>" `
  -Thumbnails -Describe -IncludeStyles -Validate `
  -unattended -nullrhi -nosplash -nopause
```

## 여는 방법

1. **로컬 파일 직접 실행 (`file://`)**
   - `index.html`을 브라우저로 연 뒤 상단 **폴더 열기** 버튼으로 위 `<출력 폴더>`를 선택하거나 폴더째 드래그 & 드롭한다.
   - `export.json` 하나만 단독으로 올려도 동작하며, `ui.json`, `Describe_*.json`, `styles/*.fancystyle.json`, `themes/*.fancytheme.json`, `thumbnails/*.png`가 함께 있으면 레이아웃·툴팁·CDO 기본값·카탈로그·썸네일이 자동으로 확장된다.
2. **정적 HTTP 호스팅 / CI 아티팩트**
   - `index.html`을 `<출력 폴더>`에 함께 두거나 `?bundle=<상대/절대 경로>` 쿼리를 붙이면 `manifest.json`을 자동으로 불러온다.

## 주요 기능

- **인스펙터**: 에셋 브라우저, `IsDataValid` 배너, 카테고리 탭 + `ShowOnlyInnerProperties` 언랩 + `All` 검색 탭, Master-Detail 컨테이너(배열·객체 맵·페어 맵), Master-Detail 선택 연동 2D/3D 썸네일 프리뷰 & 라이트박스, CDO 기본값 비교, `EditCondition` 숨김 토글, 번들 내 에셋 참조 점프.
- **다수 DA 비교**: 동일 클래스 DA 행 비교, 컬럼 선택·정렬·필터, 기준 DA 또는 행 간 차이 셀 하이라이트, 인라인 편집, CSV 내보내기.
- **Diff**: 비교용 `export.json` 스냅샷 대비 또는 로컬 편집 변경분의 `Added`/`Removed`/`Modified` 경로별 비교.
- **패치 JSON 출력 (`databridge/1`)**: `DataBridgeImportWalker` 규칙(최상위·일반 Struct 부분 병합, Array/Set/Map/Instanced/고정배열 무손실 통째 출력, `EditConst` 제외)과 사전 검증을 거쳐 `DataBridge.DryRun` / `DB: Dry-Run...`에 바로 투입할 수 있는 패치 JSON을 생성한다.
