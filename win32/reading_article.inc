/* The built-in reading page is a plain text document. */
static const char reading_article[] =
    "A slim notebook lies open on the desk. The screen takes a moment to warm, and a pale rectangle comes into view. "
    "Inside it there is a column of text, wide enough to read without losing your place. The rest of the page is quiet.\n\n"
    "I used to think a reading window should make the most of every pixel. A sidebar could hold the table of contents, "
    "and a strip below the title could fit another row of buttons. On a small screen those things soon became the page. "
    "The article was what I had to look past them to find.\n\n"
    "A line is easier to follow when the next one begins where you expect it. That is also a good reason to leave the "
    "edges alone. The blank space gives your eyes a place to return to, especially after you have looked away.\n\n"
    "One afternoon I kept the same paragraph open while I tried several backgrounds. The difference was easiest to see "
    "near the end of the day. The paler blue looked a little like the window beside my desk. The warmer shade reminded "
    "me of the inside cover of a paperback. Both made the darker letters easy to find.\n\n"
    "I left the navigation near the top. When a paragraph is close to the foot of the screen, the wheel moves it into "
    "view. A full page jump is useful when skimming. If I open something else in another tab, I want to come back to "
    "the same sentence rather than hunt for it by sight.\n\n"
    "There is a small satisfaction in reaching the last paragraph and having a little room below it. A book does this "
    "without asking: the text stops, and the paper goes on for a while. The screen can afford that pause too.\n\n"
    "By then the room is darker. The computer is still humming, and the window on my desk has become a reflection. "
    "I leave the page open where it is. Tomorrow I will know where to start.";

#ifdef TB_WIN32_SMOKE_TEST
/* Extend only the smoke document so scrolling exercises cache eviction. */
static const char scroll_fixture[] =
    "\n\nCache regression fixture. These lines force the first band out of the ring. "
    "A second visit to the beginning must restore the same pixels and article heading.";
#endif
