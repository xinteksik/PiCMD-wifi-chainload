// Unmodified LoadRtcTime from radius75/PiCMD fbe362d, src/main.cpp.
#define RTC_SAVE_PATH "/PICMD-RTC.TXT"
static void LoadRtcTime()
{
	FIL f;
	if (f_open(&f, RTC_SAVE_PATH, FA_READ) != FR_OK)
		return;		// first run, or nobody has set the clock yet
	char text[64];
	UINT got = 0;
	FRESULT res = f_read(&f, text, sizeof(text) - 1, &got);
	f_close(&f);
	if (res != FR_OK || got < 19)
		return;
	text[got] = 0;

	// Fixed layout, parsed by position rather than with sscanf: the format is
	// ours, and this way a short or corrupt file cannot run off the end.
	for (int i = 0; i < 19; ++i)
	{
		bool digit = (i != 4 && i != 7 && i != 10 && i != 13 && i != 16);
		if (digit && (text[i] < '0' || text[i] > '9'))
			return;
	}
	unsigned year = (text[0]-'0')*1000 + (text[1]-'0')*100 + (text[2]-'0')*10 + (text[3]-'0');
	unsigned mo   = (text[5]-'0')*10 + (text[6]-'0');
	unsigned d    = (text[8]-'0')*10 + (text[9]-'0');
	unsigned h    = (text[11]-'0')*10 + (text[12]-'0');
	unsigned m    = (text[14]-'0')*10 + (text[15]-'0');
	unsigned s    = (text[17]-'0')*10 + (text[18]-'0');
	unsigned wd   = (got > 20 && text[20] >= '0' && text[20] <= '6') ? (unsigned)(text[20]-'0') : 0;

	if (year < 1980 || year > 2079)
		return;
	piCMDHD.rtc.SetDateTime((u8)s, (u8)m, (u8)h, (u8)d, (u8)mo, (u8)(year % 100), (u8)wd);
}
