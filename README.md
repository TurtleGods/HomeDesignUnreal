# Homeform Studio — Unreal 版

以 Unreal Engine 5.9 製作的居家設計程式，由 Godot 版 Homeform 移植而來，之後獨立維護。開啟後是平面圖：平面圖／3D／自由漫遊三種視圖、滑鼠跟隨放置、分類目錄，家具以「物件套件」安裝。與 Godot 版的逐項對照見 [FEATURE-INVENTORY.md](FEATURE-INVENTORY.md)，開發紀錄見 [DEVELOPMENT.md](DEVELOPMENT.md)。

## 啟動

需要 Unreal Engine 5.9、Visual Studio 2022 的 C++ 編譯工具與 Windows SDK 10.0.22621 或更新版本。

雙擊 `Play-B09.cmd`，或在此目錄執行：

```powershell
.\Start-B09.ps1
```

腳本先編譯，首次自動生成地圖，然後開啟視窗。引擎會依序在 `F:\Epic\UE_5.9`、`%USERPROFILE%\Epic Games\UE_5.9`、`%ProgramFiles%\Epic Games\UE_5.9` 尋找，其他位置用 `-EngineRoot` 指定。`-EditorOnly` 開啟編輯器；`-BuildScene` 依 JSON 重新生成地圖；`-Package` 打包（見「打包與發佈」）。

## 專案

左上角「新增／開啟／儲存／另存」。

| 操作 | 功能 |
| --- | --- |
| 新增 | 空白房間、B9 範例平面圖、B03F07 平面圖 |
| 開啟 (Ctrl+O) | 選一份 `.homeform.json` |
| 儲存 (Ctrl+S) | 存回開啟的檔案；內建範例第一次儲存會存到 `Projects` 資料夾，不覆寫範例 |
| 另存 (Ctrl+Shift+S) | 選位置與檔名 |

有未儲存的修改時，換專案或關閉視窗前會先詢問。下次啟動會回到上次開啟的專案。右下「專案」可以改專案名稱。

沒有選取物件時，右側顯示房間：空白房間可改寬、深、天花板高（全高的牆跟著調整）、地板與牆面的顏色及材質，並可在後牆、左牆加門洞或窗戶。

## 視圖與操作

| 視圖 | 說明 |
| --- | --- |
| 平面圖 | 正上方俯視，40 m 地面與 1 m 格線；地板區域的備註文字顯示在圖上 |
| 3D | 可旋轉的剖面視角（天花板隱藏） |
| 自由漫遊 | 無碰撞的第一人稱攝影機，人物維持原位 |

| 操作 | 功能 |
| --- | --- |
| 左鍵點選／拖曳 | 選取／在地面移動 |
| Shift＋左鍵 | 在場景或「物件」清單逐件加入或移出多選。放開 Shift，拖曳任一已選物件一起平移。Esc 清除選取，Ctrl+Z 復原整次移動 |
| 拖曳箭頭（選取解除凍結的結構，或空白房間本身） | 地板區域調寬、深；牆、門、窗調長度，在 3D 另可調高度。另一側固定不動。家具的尺寸在右側輸入 |
| 中鍵拖曳、滾輪 | 平移、縮放（WASD 也可平移） |
| 右鍵拖曳 | 旋轉視角（僅 3D） |
| Home | 回到房間 |
| Tab、P | 平面圖↔3D、進出自由漫遊 |
| Q / E | 旋轉 15° |
| Delete、Ctrl+D | 刪除、複製 |
| Ctrl+Z / Ctrl+Y | 復原／重做 |
| I、右下角的鴿子圓球 | 開啟／收起 AI 助理（規劃房間、建立家具），Esc 也可收起。圓球發光表示 AI 正在設計或建立家具，亮點表示有新回覆。攝影模式不顯示 |
| K、U | 鎖定選取物件、凍結／解除結構 |
| F、M、N | 選取燈具開關（選到冰箱、窗簾時是開關它）、燈具總開關、日光／夜間 |
| B | 漫遊照明：一般補光／僅燈光 |
| G | 畫質：標準／高畫質（Lumen 全域光與反射），會記住 |

結構預設凍結；凍結時點擊會穿過牆與地板選到後面的家具，要選結構請用左側「物件」分頁。

### 文字或參考圖設計與渲染審查

開發版直連模式下，開啟格局後，在「規劃房間」輸入「使用現有家具與材質設計北歐風客餐廳」。可以附上參考照，也可以直接按「送出並自動審查一次」。程式先試擺、渲染室內視角，再請 AI 對照需求和選附的照片修訂提案。審查會額外傳送圖片並產生一次 API 費用。普通「送出」可只取得初稿。兩種方式都要按「套用到目前的設計稿」才會修改原稿。詳見[安裝與測試說明](Docs/ROOM-REVIEW.md)。

### 建立家具

在 AI 助理的視窗切到「建立家具」：加入 1 到 4 張照片，填整體的寬、深、高（圓形在寬填直徑，深可留空），勾選需要的功能，按「開始建立」。AI 看照片寫出做法，模型與材質在這台電腦上計算，完成後可對照照片，「放進房間」或寫下要修改的地方。

- 需要自己的 OpenAI API key：把 key 單獨放在一行，存成 `%USERPROFILE%\.homeform\openai-key.txt`。照片、尺寸、說明與模型預覽會傳給 OpenAI，費用由這把 key 的帳戶支付。每次建立或修改共用 US$0.10 預算，包含自動修正和審查。開發版顯示預估與用量換算費用，正式版不顯示內部成本。
- 完成的家具在目錄「家具別」的「我的家具」。修改後，房間裡已放的同一件會一起更新。
- 照片、填寫的內容和每一版模型存在 `%LOCALAPPDATA%\HomeformB09\Make`，只在這台電腦，不會同步到雲端。
- 尺寸、幾何及指定功能未通過本機檢查的版本不會匯入。零件分離、表面未封閉及可能的深度重疊會提示人工確認。重疊檢查採局部取樣，無法排除所有穿模。

| 品質 | 額外獨立審查 | 使用方式 |
|---|---:|---|
| 快速 | 0 | 建模自檢與本機檢查 |
| 標準（預設） | 最多 1 次 | 查看評分和改善建議，自行決定要不要修改 |
| 精緻 | 最多 3 次 | 在步數與預算內自動修正，再比對照片，保留得分較高的合格版本 |

評分代表 AI 對可見細節的判斷。滿分 100 分，包含輪廓 30、比例 20、材質 20、結構 15、細節 10、功能 5。精緻模式達 90 分停止，80 到 89 分最多再改善一次，60 到 79 分要求修正，低於 60 分要求重新考慮建模方式。若審查未完成，仍可取得通過本機檢查的版本，請依提示核對預覽。

按「將審查建議填入修改內容」可以先編輯文字。「送出修改」才會開始新一輪建模並使用新一筆預算。

### 左側三個分頁

- **目錄**：結構（地板區域、天花板、牆、柱子、橫樑、門、拉門、窗）、家具、廚房、燈光、人物，可收合與搜尋。點選後半透明預覽跟著滑鼠，左鍵放下，右鍵／Esc 取消。
- **物件**：場景裡所有物件，依所在房間（地板區域）分組，可篩選；點一下就選取並把鏡頭帶過去。
- **燈源**：所有燈具的開關清單，上方是總開關與「僅燈光照明」。燈具可在右側取名（開關名稱）。按 M 全開或全關所有燈具、燈面發光及漫遊補光（3D 編輯補光由 B 獨立控制），並同步改寫每盞燈的開關。日光、2D 平面圖照明及各燈亮度保持不變。全關後可單獨開一盞燈，下次按 M 仍會全開。先前單獨關閉的燈也會一起開啟。

### 掛衣服與多選

在平面圖或 3D 放好衣桿後，選木衣架或附衣架的衣物，將游標移到橫桿附近。預覽對準後左鍵掛上，右鍵取消。拖曳已掛物件可沿桿移動，拖離或按「解除掛載」即可取下。Q／E 調整角度，Ctrl+D 複製到同一支桿上。移動、旋轉或縮放衣桿時，掛載物件會保持相對位置。刪除衣桿時可選擇保留衣物。存檔會記住掛載關係。

「家具屬性」中的「可掛衣服」定義橫桿有效長度、頂面高度、距背面深度與預設掛角。「可被懸掛」定義掛鉤接觸點，X、Z 以物件底部中心為原點，高度從底部量起。兩種用途擇一。直接修改衣物的場景位置會解除掛載。衣物為靜態模型，排列時請自行預留間距。

多選期間可拖曳平移、按 Q／E 繞選取物件的平均位置旋轉、Ctrl+D 複製整組、Delete 刪除整組。右側旋轉欄顯示主選物件角度，輸入新角度會讓每件物件轉過相同角度。複製後自動選取副本。每次整組操作可一次復原。材質、尺寸、位置數值、鎖定與其他屬性只改主選物件。多選不儲存為固定群組。

衣桿與衣物一起選取時，副本會掛在新衣桿上。若多選未包含衣物所屬的衣桿，整組移動或旋轉會讓該衣物脫離原桿，整組複製則只有副本脫離。刪除衣桿時，若有未選取的衣物，會詢問是否一併刪除。

### 右側屬性

選取物件後可編輯：名稱、寬深高、離地高度、旋轉、平面位置 X／Z，以及依物件種類出現的欄位。

| 物件 | 欄位 |
| --- | --- |
| 結構、內建家具 | 顏色（從色卡挑選，或用色輪、色碼 #RRGGBB 自訂；選了顏色會取代貼圖材質）；牆、地板、柱子另可選材質、紋理寬／長、紋理方向 |
| 地板區域 | 平面圖備註、是否為室外（不加天花板） |
| 門、窗、拉門 | 開口寬、開口高；窗另有窗台高、下方固定玻璃高；拉門有開啟程度（-100% 到 100%，正負代表往哪一側開） |
| 燈具 | 開關、開關名稱、亮度、色溫、照射範圍、是否投射陰影；燈條另有燈珠密度、每公尺流明、調光，並顯示總燈珠數與總流明 |
| 吊燈 | 吊線長度、燈罩直徑、吊掛高度（加長吊線時燈罩大小不變） |
| 套件家具 | 類型、可以坐、座面高、座面寬、椅背傾角、作為燈具、可放在桌面／檯面上 |
| 人物 | 坐到最近的座位／站起來 |

### 柱子與橫樑

在「目錄」的「結構」選柱子或橫樑。柱子預設 50 × 50 cm，從地面延伸至天花板。橫樑預設長 240、深 30、樑高 40 cm，頂面跟著房間天花板，右側會顯示樑下淨高。3D 可以拖曳樑底調整樑高。

平面圖會優先選取樑下的家具，要選橫樑可從「物件」分頁選取。

平行或直角交接的柱、橫樑與牆會在編輯完成時裁切重疊部分，斜角交接仍有限制。

**距牆淨距**：選取家具時，場景中畫出四個方向到最近牆面的距離；右側可直接輸入數值把家具移到那個距離（0 是貼牆，負值代表重疊）。

選取燈具時，場景中會標出實際光源的位置。

### 材質

內建白色粉刷牆面和白色瓷磚。從「安裝物件或材質包」選擇 Homeform 材質 ZIP，確認名稱、版本和數量後安裝。選取牆、地板或支援飾面的物件，用右側材質選單查看色樣、切換材質或還原純色。紋理寬高採公分，方向採角度。色樣顯示原始底色，場景中還會受到物件顏色和照明影響。

材質包按版本分開存放在 \`model-packs/.materials\`。專案記錄完整材質鍵，移至另一台電腦時需安裝相同版本的材質包。缺少時仍會保留設定。選取家具後，在右側「分部位材質」分別選擇桌面、桌腳等部位，可各自調整紋理尺寸和方向，或選「還原原始材質」。變更僅作用於該件家具。下載模型按 GLB 原有材質區分組，共用材質的零件會一起改變。未命名的區域以編號顯示，只有一個材質區的模型只能整體換材質。缺少指定材質包時保留設定並顯示原始材質。

- 在 Windows 執行 \`python -X utf8 Scripts/build_surfaces.py\`，從 [Poly Haven](https://polyhaven.com/license) 取得 CC0 貼圖，在 \`Saved/Materials\` 建立木作、牆面、磚石三包及 SHA-256 檔，每包 10 款。需 Python 3、curl.exe 和網路。每款含 2K 底色、OpenGL 法線和粗糙度，來源列在包內 LICENSE.txt。
- 自製材質包請參照 \`SourceAssets/material-packs/starter/catalog.json\` 的 homeform-material-pack-v1 結構。ZIP 根目錄放 catalog.json、引用的 JPG 或 PNG（每邊最多 4096 像素），可附 LICENSE.txt 與 README.md。每個檔案需符合清單 SHA-256。原始貼圖 ZIP 需先轉換。
- 更新中心辨識 \`materials-wood-v1.0.0\` 形式的 GitHub Release，對應 ID \`homeform-wood\` 和版本 \`1.0.0\`。每個 Release 提供一個 ZIP 及同名 .sha256，與主程式更新分開。
- 設計流程測試加上 \`-HomeformMaterialTest=<材質包資料夾絕對路徑>\` 可驗證這三個 ZIP、材質套用與存檔重載。

### 物件套件

家具來自套件（`catalog.json`，`format: homeform-model-pack-v1`，模型為 GLB）。目錄下方：

- 「可安裝的套件」列出隨程式附帶的套件，按「安裝」。
- 「安裝與管理套件」裡的「安裝物件、材質或環境套件…」可選套件 ZIP，或套件資料夾裡的 `catalog.json`。
- 安裝前會顯示名稱、版本、物件數量與安裝位置；確認後才寫入 `model-packs\<id>\<版本>`。
- 「已安裝的物件套件」可移除（需按兩次確認）。已放在場景裡的家具不會被刪除。

套件、專案與設定存放的位置：打包後的程式放在程式所在資料夾（`model-packs`、`Projects`），開發執行時放在 `Saved`。

隨附套件的模型已預先轉成 Unreal 網格。套件 ZIP 若帶有 `prepared.pak` 與 `prepared.json`（由 `Scripts\build_pack.ps1` 產生），打包後的程式會直接使用裡面預先轉好的模型；沒有的話就在執行時讀 GLB，AI 建立的家具也是如此：顏色、凹凸、粗糙度、金屬與透明都會讀入，但沒有 Lumen 距離場，間接光較粗略。

### 自由漫遊

按 P 或「自由漫遊」即可從編輯畫面中心開始，不用放人物。WASD／方向鍵平移，右鍵拖曳轉向，滾輪每格升降 5 cm（10 到 500 cm）。可穿過家具和牆壁。Home 回到編輯畫面中心並重設高度至 160 cm。Esc 返回原本的編輯視圖，同一次開啟專案期間會記住漫遊位置、高度與方向。

### 攝影模式（v0.1.6）

在自由漫遊中按 C 或點「攝影模式」，以 16:9 預覽構圖。沿用 WASD、右鍵拖曳和滾輪。按 H 切換控制面板，空白鍵輸出不含介面的 PNG。Esc 或 C 回到漫遊，P 直接返回編輯。

- 鏡頭可使用漫遊視角或 16、20、24、28、35、50、85 mm 全片幅等效焦距。開啟垂直校正會將相機俯仰鎖為水平，此時用高度調整畫面。
- 曝光每格 0.5 EV，白平衡可沿用場景或指定色溫。景深預設關閉，增加對焦距離即可使用 f/2.8。
- 每份專案提供六個機位。選擇編號後按「記錄機位」，儲存專案後即可跨次使用。「套用機位」還原視點、鏡頭和色調，場景燈光與輸出尺寸沿用目前設定。
- 進入攝影模式會暫時切到高畫質，離開後恢復原畫質。可輸出 1920×1080、2560×1440、3840×2160。4K 渲染期間畫面可能短暫停頓。按「開啟照片資料夾」檢視本機 Photos 目錄，編輯器版位於 Saved/Photos。無需網路或 API 金鑰。

### 人物視角

選取人物後，在右側人物面板按「進入人物視角」。已坐下的人物會直接從座位看出去。

| 操作 | 功能 |
| --- | --- |
| WASD／方向鍵 | 行走 |
| 左鍵點地板 | 自動繞過家具走到該處 |
| 右鍵拖曳 | 轉動視角 |
| X | 坐到最近的座椅／起身 |
| F | 打開／關上正看著的冰箱或窗簾 |
| B | 一般補光／僅燈光 |
| Esc | 返回原編輯視圖，人物留在走到的位置；坐著離開時人物留在座位上 |

關著的拉門會擋住人物，把「開啟程度」調開才能通過。

### 開關冰箱與窗簾

兩款雙門對開冰箱可以打開門，米白波浪摺紗窗簾與天光白羅馬窗簾可以收起（需家電套件 1.1.0、居家家具套件 1.26.0 以上）。

- 編輯時：選取後在右側「開關」按一下，或按 F。
- 漫遊與人物視角：看著它（2.6 公尺內），狀態列出現「按 F 打開冰箱門」之類的提示時按 F。
- 能往左也能往右開的物件（例如紗窗），右側會並列「往左打開」「往右打開」和「關上」，可以直接從一邊換到另一邊。左右以物件正面看為準。
- 漫遊時看著這種物件的左半或右半邊按 F，就往那一側開；從背面看時，提示文字會照你看到的左右顯示。編輯時按 F 則往上次的方向開。方向存在物件的 `OpenDirection` 欄位。
- 開關是直接換成另一個形狀，沒有過場動畫。狀態存在專案裡（物件的 `Open` 欄位），可以復原；鎖定的物件一樣能開關。
- 冰箱開門後門板會佔掉前方約 40 公分，人物走不過去；內部是通用配置（左冷凍、右冷藏、玻璃層板、下方抽屜、門邊置物架），不是該型號的實際內部。
- 波浪簾收到軌道左端，羅馬簾摺到上方；收起後陽光直接照進來，窗簾發亮的背光也跟著關掉。

要讓其他模型也能開關，在同一個套件加一個「開啟狀態」的模型，其 `properties` 寫上 `variant_of`（原模型 ID）、`variant_offset_m`（它的底部中心相對原模型底部中心的位置，glTF 座標）與 `open_label`／`close_label`（按鈕文字）。要能往兩側開，就加兩個，各自再寫上 `open_direction`（`left` 或 `right`）。這種模型不會出現在目錄裡。產生器的寫法見 `Scripts/AssetBuilders/variant.mjs` 與兩個冰箱、窗簾的產生器。

**B03 上照式間接燈槽**會依長度、每公尺流明及調光百分比計算總流明。上方須留出天花板反射空間。標準畫質依房間高度、燈槽位置和照射範圍模擬反射，高畫質使用 Lumen。要單獨觀察燈槽，請開啟總開關與燈槽，選擇夜間和僅燈光模式。

**漫遊照明**：總開關開啟且選擇「一般補光」時，鏡頭帶一盞不投影的柔光，沒放燈的房間也看得清楚；「僅燈光」時只有放進去的燈具與日光，用來看實際的燈光效果。下照式吊燈打到地板、桌面後的反彈由 Lumen 計算，需在「高畫質」才有。

## 線上更新

右下「檢查更新」會向 `github.com/TurtleGods/HomeDesignUnreal` 的 Releases 查詢，列出比目前新的主程式與物件套件，以及尚未安裝的套件。每個下載都先驗證 SHA-256 才會安裝。

- 物件套件：下載後直接安裝，不必重新啟動。
- 主程式：下載並驗證後，由獨立的更新器解開、等程式關閉、換掉主程式的檔案（`HomeformB09.exe`、`Engine`、`HomeformB09\Binaries`、`HomeformB09\Content`）再重新啟動。新版若在 4 分鐘內沒有正常啟動，會自動還原成舊版。專案、已安裝的套件與設定不會被動到。舊版保留一份在程式旁的 `.homeform-backup-…` 資料夾。

發佈的標籤與附件名稱必須符合：

| 內容 | 標籤 | 附件 |
| --- | --- | --- |
| 主程式 | `vX.Y.Z`（與 `Config\DefaultGame.ini` 的 `ProjectVersion` 相同） | `Homeform-Windows.zip`、`Homeform-Windows.zip.sha256` |
| 物件套件 | `models-<slug>-vX.Y.Z`（套件 id 為 `homeform-<slug>`） | 唯一的一個套件 ZIP 與同名 `.sha256` |

草稿與預先發行版會被略過。Repository 必須是公開的（程式裡不放任何憑證）。

## 打包與發佈

```powershell
# Windows 預設 Shipping 搭配增量 Cook，亦可用 .\Start-B09.ps1 -Package
.\Scripts\package.ps1

# 完整 Cook
.\Scripts\package.ps1 -IterativeCook:$false

# 發佈前想看紀錄檔與自我檢查結果時，改打包 Development 版
.\Scripts\package.ps1 -Configuration Development

# 產生一個物件套件的發佈檔（含預先轉好的模型）：Saved\Release\homeform-<slug>-<版本>.zip 與 .sha256
.\Scripts\build_pack.ps1 -Pack lounge
```

Windows 主程式預設使用 Shipping。Shipping 和 Development 都預設啟用增量 Cook，讓 Unreal 重用 `Saved/Cooked` 的有效資產。第一次使用、切換資產格式或快取失效時可能完整重建。增量模式保留資產版本資訊，仍會建立完整的發布檔。升級引擎或變更序列化格式後建議加上 `-IterativeCook:$false` 執行完整 Cook。

主程式與物件套件分開 Cook。主程式保留共用材質、人物、地圖、UI 與型錄，排除 `/Game/Homeform/Models`。更新主程式不會刷新套件的 Cook 快取。

`build_pack.ps1 -Pack lounge` 只匯入該套件，在 `Saved/PackBuild/lounge/` 產生獨立的 `prepared.json`、`packages.txt` 與 `Cooked/Windows/`，不改寫全域型錄。首次建置請省略 `-SkipCook`。只有同一套件已完成 Cook 且輸入指紋相符時，才可用 `-SkipCook` 重用結果。要更新編輯器的完整型錄，請另行執行 `import_catalog.py`。

打包出來的程式在 `Saved\Packaged\Windows`，可以整個資料夾複製到別處執行。

發佈用的是 Shipping 版（自 v0.1.16 起）。它不寫紀錄檔，設定檔存在 `%LOCALAPPDATA%\HomeformB09`，不在安裝資料夾內；專案檔與已安裝的套件仍在安裝資料夾。主程式是 `HomeformB09\Binaries\Win64\HomeformB09-Win64-Shipping.exe`。

打包後的自我檢查要用 Development 版，因為結果寫在紀錄檔裡：

```powershell
& .\Saved\Packaged\Windows\HomeformB09\Binaries\Win64\HomeformB09.exe -HomeformPackagedSmoke -RenderOffscreen -ResX=1280 -ResY=720 -unattended
```

結果寫在 `Saved\Packaged\Windows\HomeformB09\Saved\Logs\HomeformB09.log`，成功標記為 `HOMEFORM_PACKAGED_READY … failures=0`。同一道指令對 Shipping 版只能確認程式能啟動並正常結束（結束碼 0），看不到失敗項數。

更新器安裝完成後會刪除它用過的 ZIP。用 `-HomeformUpdateZip=` 測試更新時請指向複本，不要指向 `Saved\Release` 裡要發佈的那一份。

目前的發佈方式是手動：打包後用 `gh release create <標籤> <ZIP> <ZIP>.sha256` 建立 Release。

`.github\workflows\release.yml` 可以代替這兩步（打包並建立 Release），但只能在 GitHub 的 Actions 頁面手動啟動並輸入標籤，推送標籤不會觸發它。Unreal 無法安裝在 GitHub 提供的執行機上，所以它需要一台自架的 Windows 執行機（標籤 `unreal`）；這個流程目前**尚未實際跑過**。

macOS：程式裡已加入 Mac 的路徑與更新器分支，但這台機器無法編譯或驗證，狀態見 [FEATURE-INVENTORY.md](FEATURE-INVENTORY.md)。

## 資料與重建

- 平面圖來源在 `SourceAssets\Projects`。修改 `B9.homeform.json` 後要執行 `.\Start-B09.ps1 -BuildScene` 與 `python Scripts\prepare_runtime.py` 重建地圖與執行時資料。B9 的 152 個結構區塊預先建在地圖裡（有距離場，Lumen 品質最好）；需要裁切的牆段、修改過的結構與其他專案的結構在執行時用方塊建立。
- 編輯牆壁後，平行或垂直相交的牆段會自動裁切重疊部分。門洞、窗牆和拉門牆優先保留開口。移開或刪除相鄰牆後，牆面會恢復。這項處理保留原始尺寸，不修改存檔格式。斜交牆、房間外殼、柱子、家具與匯入模型不參與裁切。
- 模型、材質、人物的轉檔腳本在 `Scripts`（`import_catalog.py`、`import_materials.py`、`import_person.py`、`build_runtime_materials.py`），用法見 [DEVELOPMENT.md](DEVELOPMENT.md)。
- 座標：`Unreal(X,Y,Z)=Godot(X,Z,Y)*100`（公尺轉公分），旋轉方向同步轉換。

## 自動檢查

```powershell
$editor = "$env:USERPROFILE\Epic Games\UE_5.9\Engine\Binaries\Win64\UnrealEditor-Cmd.exe"

# 佈置流程（放置、編輯、專案、材質、門窗、人物、套件）：完成標記 HOMEFORM_DESIGN_SMOKE_COMPLETE failures=0，截圖在 Saved\Screenshots
& $editor "$PWD\HomeformB09.uproject" -game -RenderOffscreen -ResX=1600 -ResY=900 -HomeformDesignSmoke -unattended

# 開關冰箱與窗簾：完成標記 HOMEFORM_OPEN_COMPLETE failures=0，截圖在 Saved\Tests\Open
& $editor "$PWD\HomeformB09.uproject" -game -RenderOffscreen -ResX=1600 -ResY=900 -HomeformDesignSmoke -HomeformOpenSmoke -unattended

# 家具功能（坐、開門、左右開、放東西、掛衣服、發光）：先執行 node Scripts/AiLab/functions-pack.mjs；完成標記 HOMEFORM_FUNCTION_COMPLETE failures=0，截圖在 Saved\Tests\Functions
& $editor "$PWD\HomeformB09.uproject" -game -RenderOffscreen -ResX=1600 -ResY=900 -HomeformDesignSmoke -HomeformFunctionSmoke "-HomeformPackZip=$PWD\Saved\AiLab\functions-pack" -unattended

# AI 助理的圓球與視窗（不送出請求）：完成標記 HOMEFORM_AI_COMPLETE failures=0，截圖在 Saved\Screenshots
& $editor "$PWD\HomeformB09.uproject" -game -RenderOffscreen -ResX=1600 -ResY=900 -HomeformDesignSmoke -HomeformAiSmoke -unattended

# 建立家具（用錄好的回答代替 AI，不送出請求、不花錢）：完成標記 HOMEFORM_MAKE_COMPLETE failures=0，截圖在 Saved\Screenshots
& $editor "$PWD\HomeformB09.uproject" -game -RenderOffscreen -ResX=1600 -ResY=900 -HomeformDesignSmoke -HomeformMakeSmoke "-HomeformMakePhoto=<任一張照片>" "-HomeformMakeScript=$PWD\Scripts\AiLab\make-stand-in.mjs" "-HomeformPackRoot=$PWD\Saved\Tests\MakePacks" -unattended

# B03 標準與高畫質間接光。需要 Saved/model-packs 中的 homeform-b03 及 Scripts/AiLab 的 sharp。
# Unreal 結束後再執行畫面檢查，對照燈具開關及只有直接上照的基準畫面。
& $editor "$PWD\HomeformB09.uproject" -game -RenderOffscreen -ResX=1280 -ResY=720 -HomeformDesignSmoke -HomeformUplightSmoke -HomeformRuntimeModels "-HomeformProject=$PWD\SourceAssets\Projects\B03F07-Bedroom-Updated.homeform.json" "-HomeformPackRoot=$PWD\Saved\model-packs" -unattended -nosound
node Scripts/check_b03_lighting.mjs

# 資料層與更新邏輯的單元測試
& $editor "$PWD\HomeformB09.uproject" '-ExecCmds=Automation RunTests Homeform.Document; Quit' -nullrhi -unattended

# 執行時模型測試：完成標記 HOMEFORM_MODEL_SMOKE_COMPLETE
& $editor "$PWD\HomeformB09.uproject" /Game/B09/Maps/B09F14 -game -RenderOffscreen -HomeformModelSmoke -ResX=1280 -ResY=800 -unattended
```

這些是功能與畫面檢查，不是照度校正或效能基準。滑鼠拖曳、檔案對話框等真人操作沒有自動檢查。

### 白狗木框畫

在「檢查更新」中安裝[白狗木框畫](https://github.com/TurtleGods/HomeDesignUnreal/releases/tag/models-art-v1.1.0)，或從目錄選「安裝物件或材質包…」直接開啟下載的 ZIP。

- 原本的暖居材質包已拆到種類套件：深灰編織布與焦糖橘絨布在「布料」，天然橡木在「木作」1.2.0，暖米色礦物塗料在「牆面」1.1.0。
- 白狗掛畫的畫芯為 34.5 × 43.49 cm，連框為 37.5 × 46.49 cm，厚 2.2 cm。框和畫芯可分別換材質。放置時預設底部離地 135 cm，請將背面對齊牆面。模型包含畫芯原圖與木紋，可獨立安裝。
- 重建掛畫時執行 `node Scripts/build_poster.cjs SourceAssets/wall-art/white-dog.png`，木紋取自 `SourceAssets/material-packs/wood/natural-oak`。將 `Saved/Posters/white-dog` 內的 catalog.json 與 models 資料夾一起壓成 ZIP。
