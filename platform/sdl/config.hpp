// Keys of the app itself. Both are public by design: the Trakt app signs in with PKCE and has no secret, and OpenSubtitles counts
// downloads per internet address. Empty OPENSUBTITLES: people can fill in a key of their own on the setup page.
#pragma once
constexpr const char* TRAKT_ID = "nElKw4xxDjANFTuup2mPQi7bg5mQiZg7mrbnP8i88Xk";
constexpr const char* OPENSUBTITLES = "";
