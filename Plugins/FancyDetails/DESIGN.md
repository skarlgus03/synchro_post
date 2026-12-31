---
name: FancyDetails Design System
version: 1.0
atmosphere: Linear x Unreal Engine 5 Starship (High-density professional dark tool UI)
target_engine: Unreal Engine 5.9 (Slate C++ / External HTML Viewer)
base_grid_px: 4
radius:
  panel: 6
  control: 4
  pill: 10
control_heights:
  standard: 24
  compact: 20
  tab: 32
  asset_row: 28
  master_row_2line: 44
  header: 40
  toolbar: 34
---

# FancyDetails DESIGN.md

> **역할**: `Plugins/FancyDetails/`(에디터 내부 Slate UI + 외부 HTML 뷰어)의 **단일 시각·UX 계약서**다.
> 새로운 패널·버튼·배너·뷰포트를 추가하거나 수정하는 모든 엔지니어/AI는 이 문서의 토큰, 컴포넌트 규격, Do's & Don'ts를 따른다.

---

## 1. Visual Theme & Atmosphere

- **기준 감성**: **Linear × UE 5.9 Starship**
  - 짙은 무채색 표면 계층(4단계) 위에 **1px 얇은 경계선**으로 구역을 나누고, **액센트 컬러는 선택·활성·핵심 1개 액션에만 절제해서 사용**한다.
  - UE 5.9 `IDetailsView` 내부는 `FAppStyle` 다크 스타일로 고정되어 있으므로, 외곽 쉘이 기본 Details 뷰와 자연스럽게 이어지도록 조화를 최우선으로 둔다.
- **기본 밀도**: `IDetailsView`는 **`Card` 스타일을 기본값**(`FDetailsViewStyleKeys::Card()`, 패딩 `8px`·카테고리 간격 `8px`·둥근 헤더, UE 5.9 `DetailsViewStyle.cpp:260-305`)으로 사용한다. `Classic`은 `View ▾` 메뉴에서 전환한다.

---

## 2. Color Tokens & Surface Elevation

기존 `.fancytheme.json` 10개 토큰과 **100% 하위 호환**을 유지한다. 파생 토큰 5종(`Track`, `Elevated`, `BorderSubtle`, `BorderStrong`, `HoverOverlay`)은 `FFancyThemeData` 메서드로 현재 테마 팔레트(다크/라이트 휘도 판별 포함)에서 자동 계산한다.

### 2.1. 표면 계층 (깊이 순서: 아래 → 위)

| 토큰 | 역할 | 계산 기준 (`FFancyThemeData`) |
|---|---|---|
| `TrackBackground` | 토글 캡슐 트랙, 검색 입력창 내부 | `GetTrackBackgroundColor()` (Shell보다 한 단계 어둡게) |
| `ShellBackground` | 최외곽 창 배경, 툴바 배경 | `ShellBackgroundColor` |
| `PanelBackground` | 둥근 카드 패널(에셋 브라우저, Master 리스트, 프리뷰, 상단 헤더) | `PanelBackgroundColor` |
| `ElevatedBackground` | 즉시 실행 커맨드 버튼, 드롭다운, 배지/칩 표면 | `GetElevatedBackgroundColor()` (Panel보다 한 단계 밝게) |

### 2.2. 경계선 · 텍스트 · 상태

| 토큰 | 역할 |
|---|---|
| `BorderSubtle` (`GetBorderSubtleColor()`) | 카드 외곽선, 패널 내부 구분선 (`1px`) |
| `BorderStrong` (`GetBorderStrongColor()`) | 커맨드 버튼, 입력창, 활성 카드 테두리 (`1px`) |
| `AccentColor` | 활성 탭 하단 바, `Primary` 버튼, 선택 좌측 3px 바, ON LED |
| `SelectedItemColor` | 리스트 선택 행 배경, 활성 토글 배경 |
| `HoverOverlay` (`GetHoverOverlayColor()`) | 비선택 행·Ghost 버튼 호버 배경 |
| `TextPrimaryColor` / `TextMutedColor` | 주 텍스트 / 보조·메타·비활성 라벨 |
| `ValidBadgeColor` / `WarningBadgeColor` / `ErrorBadgeColor` | 상태 필 및 검증 배너(원색 배경 통채우기 금지, 반투명 틴트 + 좌측 3px 실선) |

---

## 3. Typography & Spacing Scale

### 3.1. 타이포그래피 & 스케일 (5단계 + 동적 조절)

| 역할 | 기본 크기 / 굵기 | 사용처 |
|---|---|---|
| **Asset Title** | `12pt` Bold | 상단 헤더 현재 에셋명 |
| **Tab / Row Title** | `9.5pt` Bold/Regular | 상단 탭 라벨, Master 리스트 주 제목, 프로퍼티 좌측 라벨 |
| **Body / Control** | `9pt` Regular | 버튼 라벨, 에셋 브라우저 행 |
| **Section Header** | `8pt` Bold | `SAME CLASS`, `PANELS` 등 구역 라벨 |
| **Meta / Index / Spec** | `8pt` Mono (`Consolas` / `Regular`) | `#0` 인덱스 칩, 클래스 필, 개수 배지 |

- **창 전체 크기 배율 (`UI Scale`)**: 최상단 `SDPIScaler`로 `85% / 100% / 115% / 130%` 조절 (`View ▾` 메뉴 및 `.fancystyle.json` `"uiScale"` 저장/복원). 가운데 `IDetailsView` 입력창까지 함께 스케일된다.
- **글꼴 및 글자 크기 보정**: `.fancytheme.json`의 `"fontPath"`(`.ttf`/`.otf` 경로)와 `"fontSizeOffset"`(`-2 ~ +6pt`, `View ▾` 메뉴 조절)로 쉘 전체 및 가운데 프로퍼티 좌측 라벨의 서체·크기를 실시간 변경한다.

### 3.3. 표준 단축키 (텍스트 입력 중 단일 키 가로채기 금지)

| 단축키 | 동작 |
|---|---|
| `Ctrl + S` | 현재 편집 중인 DataAsset 패키지 저장 (`Save Asset`) |
| `Delete` | 활성 Master-Detail 선택 요소 삭제 |
| `Ctrl + D` | 활성 Master-Detail 선택 요소 복제 |
| `Alt + Up / Down` | 활성 Master-Detail 선택 요소 위/아래 이동 |
| `F5` | `IsDataValid()` 즉시 재검증 |

### 3.2. 간격 · 반경 (4px 그리드)

- 외곽 여백 / 카드 간격: `6~8px` (`SSplitter` 핸들 `5~6px`)
- 패널 내부 패딩: `6~8px`
- 모서리 반경 (`FSlateRoundedBoxBrush`):
  - Panel Card / Banner / Preview Container: `6.0f`
  - Button / Input / Segmented / Chip: `4.0f`
  - Status Pill / Class Pill / Count Badge: `10.0f`

---

## 4. Layout & Resizing Architecture

창은 **상단 3단 + 본문 3단 `SSplitter`** 구조를 따른다:

1. **Asset Header**: 에셋 아이콘 배지 + 굵은 에셋명 + `Unsaved` 필(Dirty 시) + `UClass` 필 + 우측 `Valid/Warning/Error` 상태 필 + **`Save Asset`** 버튼(Dirty 때 `Primary` 강조).
2. **Toolbar (3구역 분리)**:
   - **좌측 사이드 패널 토글 캡슐**: 별도 `PANELS` 텍스트 없이 `TrackBackground` 캡슐 안에 좌측 패널(`Assets`: `RC_SidePanelLeftOpen/Close.svg`) · 우측 패널(`Preview`: `RC_SidePanelRightOpen/Close.svg`) — 패널 방향과 열림/닫힘 아이콘 + 활성 액센트 필로 상태 토글임을 즉시 구분.
   - **중앙 좌 `View ▾` 메뉴**: `Theme` 4종 + `Details Style (Card / Classic)` + **`Export Layout (.fancystyle.json)`** *(기존 `Save Style`을 이름 변경·통합해 DA 저장과 혼동 차단)*.
   - **우측 `UToolMenus("FancyDetails.Toolbar")`**: `Actions`(`CallInEditor`) + `Tools`(`Revalidate`, `DataBridge` `DB: Export` / `DB: Describe` / `DB: Dry-Run...`) 호스팅 — 외부 플러그인 계약 100% 보존.
3. **Validation Banner (이슈 시에만 노출)**: 반투명 틴트 + `1px` 외곽선 + **좌측 `3px` 상태 실선** + SVG 아이콘 + 오류/경고 목록.
4. **Workspace (`SSplitter` 3단 + Master-Detail `SSplitter`)**:
   - `[Asset Browser (기본 200px, 최소 130px)]` | `[Center Tabs + Content]` | `[Preview Drawer (기본 320px, 최소 220px)]`
   - 패널을 토글로 접었다 다시 켜도 직전 조절 폭을 기억한다.

---

## 5. Component & Button Specification (6종 규격)

모든 커스텀 버튼·카드는 공용 빌더 `FancyUI::` (`FancyUIPrimitives.h/.cpp`)로만 생성한다:

| 규격 | 치수 · 반경 | 용도 |
|---|---|---|
| **`Primary`** | `H 24 · Pad(10,3) · R 4` | 구역당 최대 1개 (`Save Asset` Dirty 시, Master `+ Add`) |
| **`Command`** | `H 24 · Pad(9,3) · R 4` | 즉시 실행 액션 (`Revalidate`, `DB: Export/Describe/Dry-Run…`, `CallInEditor`) |
| **`Ghost`** | `H 24 · Pad(8,3) · R 4` | 드롭다운 트리거(`View ▾`), 보조 링크 |
| **`Toggle`** | `H 22~24 · Pad(8,2) · R 4` | On/Off 옵션 (`Dirty` 필터 등) |
| **`PanelToggle`** | `H 22~24 · Pad(7,2.5) · R 4` (트랙 내) | 좌/우 사이드 패널 토글(`Assets`, `Preview`) — UE 5.9 `RC_SidePanelLeft/Right` 열림·닫힘 SVG + 활성 액센트 필 |
| **`Icon-Only` / `Danger`** | `24×24 · R 4` | `Dup`, `Up`, `Down`, `Del` (ToolTip + 단축키 표기 필수; Danger는 Hover만 적색) |

- **상단 탭 바**: `SScrollBox` 가로 스크롤 + 비활성 `TextMuted` / 활성 `TextPrimary Bold` + 하단 `2px Accent` 바 + 컨테이너 탭 항목 수 `CountChip`.
- **Master-Detail 행**: 2줄 카드형 (`#N` 인덱스 필 + 굵은 타이틀 + 보조 요약 + 좌측 `3px` 액센트 바 + `SelectedItemColor` 배경), 키보드 단축키(`Delete`, `Ctrl+D`, `Alt+Up/Down`).
- **에셋 브라우저 행**: `H 28px`, 좌측 `2px` 선택 바 + 에셋명 + 우측 주황 `DirtyDot`.

---

## 6. 2D / 3D Preview Boundary (1차 / 2차 분리)

- **1차 (이번 범위)**: 우측 `SSplitter` 드로어 카드 프레임 + 상단 세그먼트 모드 스위처(`Custom` / `2D (N)` / `3D (N)`)까지 규격화. `SFancyPreview2DPanel` / `SFancyPreview3DPanel` 내부는 기존 동작 그대로 유지.
- **2차 (후속 예정)**: 3D 프리뷰 에셋 5종(`StaticMesh`, `SkeletalMesh`, `AnimMontage`, `AnimSequence`, `NiagaraSystem`) 하단 2탭 Inspector(`Controls` | `Details`) 및 확장 뷰포트 컨트롤(`LOD`, `Wire`, `Bounds`, `Bones`, `Montage Sections`, `-1f/+1f`) 적용.

---

## 7. UE 5.9 Slate Implementation Mapping

- **둥근 표면·외곽선**: `FSlateRoundedBoxBrush` (`Brushes/SlateRoundedBoxBrush.h`)
- **리사이즈**: `SSplitter` (`Widgets/Layout/SSplitter.h`)
- **검증된 UE 5.9 SVG 아이콘 (`FAppStyle::GetBrush(...)`, `StarshipCoreStyle.cpp` / `StarshipStyle.cpp`)**:
  - `Icons.Save`, `Icons.FolderOpen`, `Icons.Visibility`, `Icons.Layout`, `Icons.Details`
  - `Icons.Plus`, `Icons.Duplicate`, `Icons.Delete`, `Icons.ChevronUp`, `Icons.ChevronDown`
  - `Icons.Refresh`, `Icons.Export`, `Icons.Import`, `Icons.Filter`, `Icons.Search`, `Icons.Settings`
  - `Icons.Play`, `Icons.Check`, `Icons.Warning`, `Icons.Error`, `Icons.Info`
- **UE 5.9 사이드 패널 토글 SVG (`FSlateVectorImageBrush`, `Engine/Content/Slate/Starship/SourceControl/`)**:
  - `RC_SidePanelLeftOpen.svg`, `RC_SidePanelLeftClose.svg`, `RC_SidePanelRightOpen.svg`, `RC_SidePanelRightClose.svg`

---

## 8. Do's & Don'ts

- **DON'T** `WhiteBrush` 직각 네모를 패널·카드·배너·버튼에 단독 사용하지 않는다. → **DO** `FSlateRoundedBoxBrush` + `BorderSubtle`/`BorderStrong`.
- **DON'T** 패널 토글(`Assets`, `Preview`)과 즉시 실행 커맨드(`Revalidate`, `DB: Export`)에 같은 버튼 스타일을 쓰지 않는다.
- **DON'T** DA 저장(`Save Asset`)과 레이아웃 JSON 내보내기(`Export Layout`)를 혼동되는 위치/이름으로 두지 않는다.
- **DON'T** 한 구역에 `Primary` 버튼을 2개 이상 놓지 않는다.
- **DON'T** 에러/경고 배너를 채도 높은 원색 배경으로 채우지 않는다. → **DO** 반투명 틴트 + 좌측 `3px` 실선.
- **DON'T** 좌/우 드로어를 고정 `WidthOverride`로 묶지 않는다. → **DO** `SSplitter` 드래그 리사이즈.
- **DON'T** `FAppStyle` 전역 스타일을 수정해 UE 기본 에디터를 오염시키지 않는다.
