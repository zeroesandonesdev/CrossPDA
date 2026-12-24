#pragma once

#if CROSSPDA_NEWS

#include <PimItem.h>

#include "NewsFetch.h"
#include "NewsShelf.h"

// The line both News screens show under their list (spec news-feeds "A
// feed fails"): a refresh's progress, how the last one went (new articles,
// failed feeds with the reason), or why one didn't start. Shown in the
// screen, never as a popup. Loop task.
namespace news_status {

// Starts a refresh; Running if it started, else the refusal (kept for the
// status line until the next start).
news_fetch::State startRefresh();
// The status line; empty when there is nothing to say.
void statusText(pim::PString& out);
// Why a change to the feeds or articles failed.
const char* shelfText(news_shelf::Status status);

}  // namespace news_status

#endif  // CROSSPDA_NEWS
