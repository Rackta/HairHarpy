# HairHarpy UI translation — brief and glossary

HairHarpy is a desktop program for making stylized (anime / game) **hair meshes** for 3D characters, plus retopology,
UV and texture painting. Users are 3D artists (Blender, Maya, ZBrush, 3D-Coat users). It has three **rooms** (workspaces):
the **Hair room** (hair is built from curves → walls → cocoons → a mesh), the **Topology room** (retopology, UVs, modelling)
and the **Paint room** (painting textures on the model, layers, masks, bakes).

## Rules (must follow)
1. Keep EXACTLY, character for character: `%1` … `%9`, `%L1`, `%n`, HTML tags (`<b>`, `<br>`, `<p ...>`…), `\n` line breaks
   (same number), leading/trailing spaces, emoji and signs (▾ ⇶ ✕ ⧉ ★ ↻ 🔒 👁 …), key names (Ctrl, Shift, Alt, Tab, Esc,
   Space, F1, LMB, RMB, MMB, Ctrl+S…), numbers, units, file extensions, paths, URLs.
2. Keep in English: product and tool brand names — HairHarpy, ZBrush, Blender, Maya, 3D-Coat, Photoshop, Krita, Substance,
   Unreal, Unity, Godot, RizomUV, GitHub, Boosty, GoZ, PolyPen, FBX, OBJ, glTF, PLY, STL, PSD, ABR, PNG, UDIM, SDF, PBR, AO.
3. A string that is only signs / numbers / a brand name: copy it unchanged.
4. Style: short and natural UI language as a native 3D artist would expect in their software. Buttons and menu items short;
   tooltips plain full sentences. Don't add or drop information. Keep the source's punctuation style roughly (— dashes fine).
5. A `&` before a letter (menu mnemonic): you may drop it in the translation.
6. Use the glossary terms below consistently. Words in it with two meanings: pick by context (e.g. "Lock" the padlock
   — locked, can't be edited — vs "lock" of hair).

## Glossary (English — meaning — ja / ko / zh-TW / zh-CN / vi / th / id)

| English | meaning in HairHarpy | ja | ko | zh-TW | zh-CN | vi | th | id |
|---|---|---|---|---|---|---|---|---|
| lock (of hair) | one strand group / hair piece | 毛束 | 머리 다발 | 髮束 | 发束 | lọn tóc | ปอยผม | helai rambut (lock) |
| lock / locked (padlock) | can't be selected/edited | ロック | 잠금 | 鎖定 | 锁定 | khóa | ล็อก | kunci |
| curve | guide curve the hair follows | カーブ | 커브 | 曲線 | 曲线 | đường cong | เส้นโค้ง | kurva |
| anchor | control point on a curve | アンカー | 앵커 | 錨點 | 锚点 | điểm neo | จุดยึด | jangkar |
| wall | ribbon surface stretched between curves | ウォール | 월 | 牆面 | 墙面 | mặt tường (wall) | ผนัง (wall) | dinding (wall) |
| cocoon | tube-shaped volume around curves that becomes the hair mesh | コクーン | 코쿤 | 繭 | 茧壳 | kén (cocoon) | รังไหม (cocoon) | kokon |
| shell | outer surface of a lock; in UV: a UV island | シェル | 셸 | 外殼 | 外壳 | vỏ (shell) | เปลือก (shell) | cangkang (shell) |
| crown | the whorl cap at the top of the head | つむじ | 가마 | 髮旋 | 发旋 | xoáy tóc | ขวัญ | pusaran rambut |
| braid | | 三つ編み | 땋은 머리 | 辮子 | 辫子 | bím tóc | ผมเปีย | kepang |
| connector | the joint piece between braid segments | コネクター | 커넥터 | 連接件 | 连接件 | đầu nối | ตัวเชื่อม | konektor |
| guide | guide line/shape | ガイド | 가이드 | 導引線 | 引导线 | đường dẫn | เส้นนำ | panduan |
| weld | merge points/vertices into one | ウェルド | 웰드 | 焊接 | 焊接 | hàn (weld) | เชื่อม (weld) | las (weld) |
| snap | stick to a surface/point | スナップ | 스냅 | 吸附 | 吸附 | bắt dính (snap) | สแนป | snap |
| convert | turn curves/cocoons into a mesh | 変換 | 변환 | 轉換 | 转换 | chuyển đổi | แปลง | konversi |
| collision / Head Collision | the head shape hair must not go into | コリジョン / ヘッドコリジョン | 콜리전 / 머리 콜리전 | 碰撞體 / 頭部碰撞體 | 碰撞体 / 头部碰撞体 | va chạm / va chạm đầu | การชน / การชนของศีรษะ | tabrakan / tabrakan kepala |
| reference | a mesh/picture used as reference | リファレンス | 레퍼런스 | 參考 | 参考 | tham chiếu | อ้างอิง | referensi |
| retopology | | リトポロジー | 리토폴로지 | 重新拓撲 | 重拓扑 | retopo | รีโทโพโลยี | retopologi |
| polygroup | | ポリグループ | 폴리그룹 | 多邊形群組 | 多边形组 | nhóm đa giác | กลุ่มโพลิกอน | polygroup |
| edge loop / loop | | エッジループ / ループ | 엣지 루프 / 루프 | 循環邊 / 循環 | 循环边 / 循环 | vòng cạnh / vòng | ลูปขอบ / ลูป | edge loop / loop |
| UV set | a texture set (one material's UV space) | UVセット | UV 세트 | UV 集 | UV 集 | bộ UV | ชุด UV | set UV |
| seam | UV cut | シーム | 심 | 接縫 | 接缝 | đường cắt UV (seam) | รอยตัด (seam) | seam |
| bake | render detail into a texture map | ベイク | 베이크 | 烘焙 | 烘焙 | bake (nướng) → use "bake" | เบค (bake) | bake |
| layer | | レイヤー | 레이어 | 圖層 | 图层 | lớp | เลเยอร์ | layer |
| mask | | マスク | 마스크 | 遮罩 | 蒙版 | mặt nạ (mask) | มาสก์ | mask |
| brush | | ブラシ | 브러시 | 筆刷 | 笔刷 | cọ | แปรง | kuas |
| alpha (brush stamp) | | アルファ | 알파 | Alpha | Alpha | alpha | อัลฟา | alpha |
| flow (hair flow map) | direction of hair for highlights | フロー | 플로우 | 流向 | 流向 | hướng tóc (flow) | ทิศทางผม (flow) | arah rambut (flow) |
| highlight | hair shine band | ハイライト | 하이라이트 | 高光 | 高光 | vùng sáng (highlight) | ไฮไลต์ | highlight |
| material / instance | material and its instance | マテリアル / インスタンス | 머티리얼 / 인스턴스 | 材質 / 實例 | 材质 / 实例 | vật liệu / instance | วัสดุ / อินสแตนซ์ | material / instance |
| gizmo | move/rotate/scale handle | ギズモ | 기즈모 | 操縱器 | 操纵器 | gizmo | กิซโม | gizmo |
| pivot | | ピボット | 피벗 | 樞軸 | 轴心 | điểm xoay (pivot) | จุดหมุน | pivot |
| outliner | object tree panel | アウトライナー | 아웃라이너 | 大綱 | 大纲 | outliner | เอาต์ไลเนอร์ | outliner |
| viewport / view | | ビューポート / ビュー | 뷰포트 / 뷰 | 視埠 / 視圖 | 视口 / 视图 | khung nhìn | วิวพอร์ต / มุมมอง | viewport / tampilan |
| pie / pie menu | radial menu | パイメニュー | 파이 메뉴 | 圓盤選單 | 饼菜单 | menu tròn | เมนูวงกลม | menu pie |
| isolate | show only the selection | 分離表示 | 격리 | 孤立顯示 | 孤立显示 | cô lập | แยกแสดง | isolasi |
| bridge (link to another program) | send meshes to Blender/Maya/ZBrush | ブリッジ | 브리지 | 橋接 | 桥接 | cầu nối | บริดจ์ | bridge |
| Bridge (topology tool) | connect two edge rows with polygons | ブリッジ | 브리지 | 橋接 | 桥接 | nối cầu | บริดจ์ | bridge |
| relax / smooth | even out the mesh | リラックス / スムーズ | 릴랙스 / 스무스 | 鬆弛 / 平滑 | 松弛 / 平滑 | làm giãn / làm mượt | ผ่อนคลาย / ทำให้เรียบ | relax / haluskan |
| subdivision / modifier | | サブディビジョン / モディファイア | 서브디비전 / 모디파이어 | 細分 / 修改器 | 细分 / 修改器 | chia nhỏ / modifier | ซับดิวิชัน / โมดิฟายเออร์ | subdivisi / modifier |
| root / tip (of hair) | | 根元 / 毛先 | 뿌리 / 끝 | 髮根 / 髮梢 | 发根 / 发梢 | chân tóc / ngọn tóc | โคนผม / ปลายผม | pangkal / ujung |
| density / spread / taper | | 密度 / 広がり / テーパー | 밀도 / 퍼짐 / 테이퍼 | 密度 / 擴散 / 漸細 | 密度 / 扩散 / 渐细 | mật độ / độ xòe / thon dần | ความหนาแน่น / การกระจาย / เรียวลง | kepadatan / sebaran / meruncing |
| room (Hair / Topology / Paint room) | a workspace of the program | ルーム（ヘアー / トポロジー / ペイント） | 룸 (헤어 / 토폴로지 / 페인트) | 工作室（頭髮 / 拓撲 / 繪製） | 工作室（头发 / 拓扑 / 绘制） | phòng (Tóc / Topology / Vẽ) | ห้อง (ผม / โทโพโลยี / เพนต์) | ruang (Rambut / Topologi / Lukis) |
| wireframe / wire | | ワイヤーフレーム | 와이어프레임 | 線框 | 线框 | khung dây | ไวร์เฟรม | wireframe |
| polygon / vertex / edge / face / mesh | | ポリゴン / 頂点 / エッジ / 面 / メッシュ | 폴리곤 / 버텍스 / 엣지 / 페이스 / 메시 | 多邊形 / 頂點 / 邊 / 面 / 網格 | 多边形 / 顶点 / 边 / 面 / 网格 | đa giác / đỉnh / cạnh / mặt / lưới | โพลิกอน / เวอร์เท็กซ์ / ขอบ / หน้า / เมช | poligon / verteks / tepi / muka / mesh |
| undo / redo | | 元に戻す / やり直し | 실행 취소 / 다시 실행 | 復原 / 重做 | 撤销 / 重做 | hoàn tác / làm lại | เลิกทำ / ทำซ้ำ | urungkan / ulangi |
| autosave | | 自動保存 | 자동 저장 | 自動儲存 | 自动保存 | tự động lưu | บันทึกอัตโนมัติ | simpan otomatis |
