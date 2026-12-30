# 參考圖設計與渲染審查

## 使用方式

開發版的「規劃房間」支援修改目前的設計稿。在離線模式設定既有的 OpenAI API key，或以 `-HomeformAiLocal` 開啟開發版。這裡的離線模式指不登入 Homeform，AI 直連仍需要網路。正式版透過伺服器規劃新房間，目前未提供本流程。

1. 用平面或 3D 模式打開設計稿，按 I，在「規劃房間」加入參考照，描述房間、要保留的物件及風格。
2. 選「送出並自動審查一次」，讓初稿完成後自動執行一輪審查。普通「送出」或 Ctrl+Enter 只產生提案，之後仍可按「渲染預覽並請 AI 修正」。
3. 核對修訂後的動作清單。按「套用到目前的設計稿」才會變更文件，可一次復原。等待時若文件或素材清單有變動，請重新規劃。

每次審查會多發一個 OpenAI 請求，另計 API 費用。內容包含設計摘要、素材清單、提案、最近一組參考圖、相關需求、試套用報告和最多兩張室內截圖。這些截圖不含操作面板，可能包含室內照片與私人擺設。沒有背景循環重試。只有測試模式會將渲染圖另存至 Saved/Tests。

## Windows 開發環境

在專案根目錄使用 Python 3.11 和 uv。已有 Saved/RoomTools 環境時可略過第一行。

```powershell
uv venv --python 3.11 Saved/RoomTools
uv pip install --python Saved/RoomTools/Scripts/python.exe -r Scripts/RoomTools/requirements.txt
Saved/RoomTools/Scripts/python.exe Scripts/RoomTools/test_room_tools.py
.\Play-B09.cmd
```

- OpenCV 從照片和預覽提取色盤、亮度、對比、邊緣密度供 AI 比較。光照會影響數值。
- Geometry Script 計算家具旋轉後的外接矩形。OR-Tools CP-SAT 在同一地板區域內，對新加入的落地沙發、床、椅、桌和櫃求最小總位移，每軸最多 40 cm。避開現有地面障礙、門前 80 cm 及其他參與求解的家具。旋轉外接框會保守估算。這一步不處理群組、移除、舊物件移動或全屋路徑連通性。請核對支撐面上的擺飾。無解或工具失敗時保留原提案並提示。
- 試套用使用文件深拷貝，PCG 點位的空間界限用來過濾可能卡在高物件裡的機位。選擇變更集中的一個區域，用 SceneCapture2D 從不同方向取景，再還原文件與燈光。審查是單次修訂，可能有視角遮擋，修訂後可以再按一次審查。
- Python 工作在程式背景啟動。暫存檔位於 Saved/RoomTools，正常完成會清除。若環境未安裝，保留 AI 原本的圖片能力並顯示警告。

## 不連線的整合測試

先建置 HomeformB09Editor。測試需要可渲染的 GPU 和已安裝的家具與材質包，使用兩張重疊的椅子驗證座標調整、兩個機位、影像量測及還原。

```powershell
& "$env:USERPROFILE/Epic Games/UE_5.9/Engine/Binaries/Win64/UnrealEditor-Cmd.exe" "$PWD/HomeformB09.uproject" -game -RenderOffscreen -ResX=1600 -ResY=900 -HomeformDesignSmoke -HomeformFurnishSmoke -HomeformReviewSmoke "-HomeformPackRoot=$PWD/Saved/model-packs" -unattended -stdout
```

檢查日誌的 `HOMEFORM_REVIEW` 與 `HOMEFORM_FURNISH_COMPLETE failures=0`。測試沒有使用雲端模型，不代表每張照片的風格都能準確還原。
