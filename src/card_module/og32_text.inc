/* D32: texts of the video page in the camera's five languages. Copied to the heap once; og32_say() reads the copy.
 * title, aspect name, "open", upright clips, long clips, border, elapsed time, portrait screen, on, off, photo extras, movie custom DISP, animation, project name (25 characters each); Japanese in katakana, as all our menus */
static const u16 og32_txt[5][14][25] = {
    { u"视频扩展", u"视频画幅", u"全开", u"竖拍自动转正", u"延长录制时长", u"录制红框", u"正向计时", u"视频竖拍界面", u"开", u"关", u"拍照扩展功能", u"视频自定义DISP", u"载入动画", u"Wonder lantern" },
    { u"影片擴展", u"影片畫幅", u"全開", u"豎拍自動轉正", u"延長錄製時間", u"錄製紅線", u"正向計時", u"影片豎拍介面", u"開", u"關", u"拍照擴展功能", u"影片自訂DISP", u"載入動畫", u"Wonder lantern" },
    { u"ドウガカクチョウ", u"ドウガガメンヒ", u"オープンゲート", u"タテドウガカイテン", u"チョウジカンロクガ", u"ロクガアカワク", u"ケイカジカン", u"ドウガタテヒョウジ", u"オン", u"オフ", u"シャシンカクチョウ", u"ドウガカスタムDISP", u"ロードアニメ", u"Wonder lantern" },
    { u"Видеофункции", u"Кадр видео", u"Open Gate", u"Автоповорот", u"Длинная запись", u"Красная рамка", u"Время записи", u"Вертик. экран", u"Вкл.", u"Выкл.", u"Фотофункции", u"DISP для видео", u"Анимация", u"Wonder lantern" },
    { u"Video extras", u"Video aspect", u"Open", u"Auto-rotate", u"Past 29:59", u"REC border", u"Count up", u"Portrait UI", u"On", u"Off", u"Photo extras", u"Video custom DISP", u"Load animation", u"Wonder lantern" },
};
