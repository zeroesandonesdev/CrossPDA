# News

Your RSS and Atom feeds, saved as books in /News, one folder per feed.

This page is rewritten with your feeds and the latest titles after each
refresh.

## Install

1. Copy this `news` folder to `/plugins/news/` on the SD card.
2. On the device: Settings > Connectivity > Plugins: On.
3. Start File transfer on the device and open its web page on a phone or
   computer, then Plugins > News.

## Use

- Add feeds by address, or import an OPML file exported from another reader.
- Press Refresh and keep the page open until it says Done. New articles are
  saved as EPUB files in /News/<feed>/ and appear in the Library.
- Keep per feed: older articles are deleted after a refresh.
- Passwords for feeds that need them are stored unencrypted on the SD card,
  and are sent only to the feed's own site.

## Limits on stock CrossPoint

- Refreshing needs the web page open; there is no refresh on the device or
  when it goes to sleep. CrossPDA's built-in News app adds that, using the
  same files (FORMAT.md).
- Articles are text only for now.
- A feed or page in another character set than UTF-8 is read correctly only
  when the file itself declares it (the XML declaration or an HTML meta tag);
  a charset given only in the server's headers is seen for small feeds but
  not for large feeds or article pages.
- One refresh at a time, at most 8 minutes; feeds left over are named as
  failed and fetched next time.
