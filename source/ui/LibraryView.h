#pragma once
#include <grrlib.h>
#include <wiiuse/wpad.h>
#include <ogc/lwp.h>
#include <functional>
#include <vector>
#include <string>
#include "../jellyfin/JellyfinClient.h"
#include "../jellyfin/RemoteControl.h"
#include "MusicPlayerView.h"
#include "BrowseHome.h"
#include "Keyboard.h"
#include "ListFeed.h"

class LibraryView {
public:
    LibraryView(GRRLIB_ttfFont* font, GRRLIB_ttfFont* jpFont, GRRLIB_texImg* cursorTex,
                GRRLIB_texImg* ringTex,
                JellyfinClient& client,
                const JellyfinAuth& auth, const std::string& serverUrl);

    // Returns true when the user exits (B from libraries grid) OR requests play.
    // If pendingPlayUrl is non-empty on return, the caller should play that URL
    // then recreate the LibraryView; otherwise the user just navigated back.
    bool update(ir_t& ir);
    // Draws the screen; false when it drew nothing: the previous picture is
    // to stay up (a load that may end before a spinner is worth showing).
    bool render(ir_t& ir);
    void drawLoadingFrame(); // draw+flush one spinning ring frame (also called by network callback)

    // Playback finished: keep the current page and its textures (the heap
    // spills into MEM2, which keeps ~45 MB free while MPlayer runs), and
    // reload the detail page for lastItemId (fresh resume position).
    void onPlaybackFinished(const std::string& lastItemId);

    /* Why update() returned true with nothing to play: B on the libraries
     * or the profile menu's choice */
    /* SignIn: the server refused the profile's token, its password again */
    enum class Exit { Profiles, Settings, WiiFinMenu, NowPlaying, SignIn };
    Exit exitTo = Exit::Profiles;
    bool signInAgain = false;   /* loadLibraries: the token refused, leave for the sign-in */
    /* back from the Settings the profile menu opened: the home again, as
     * the settings left it (theme, home screen, library view) */
    void onSettingsClosed();

    // Name of the signed-in user (header avatar).
    void setUserName(const std::string& name) {
        userName = name; browse.setUserName(name); catalog.setUserName(name);
    }

    std::string pendingPlayUrl;           // set before returning true when the user hits Play
    std::string pendingPlayTitle;         // shown in the player's top bar
    std::string pendingPlayItemId;        // Jellyfin item id for /Sessions/Playing reporting
    std::string pendingPlayMediaSourceId; // MediaSourceId (same as itemId for transcoded streams)
    std::string pendingPlaySessionId;     // PlaySessionId from PlaybackInfo (for progress reporting)
    long long   pendingPlayStartTimeTicks = 0; // seek offset passed to the transcoder (100-ns ticks)
    long long   pendingPlayRuntimeTicks  = 0; // RunTimeTicks from Jellyfin (for progress bar duration)
    JellyfinClient::PlaybackChoice pendingPlayHow; // direct play or transcode
    bool        pendingPlayIsLive = false;   // a Live TV channel: no seek, no resume

    // Music play request (set when returning true from a music library)
    bool                              pendingPlayIsMusic  = false;
    std::vector<MusicTrack>  pendingMusicTracks;
    int                               pendingMusicTrackIdx = 0;
    bool                              pendingMusicShuffle  = false;  // the player starts shuffled

    // Episode list context for the player overlay (next/prev navigation)
    // Non-empty only when playing a TV-show episode.
    std::vector<JellyfinEpisode> pendingPlayEpisodes;   // all episodes in current season
    int                          pendingPlayEpisodeIdx; // index of current episode in the list
    std::string                  pendingPlaySeriesId;   // for re-fetching URLs on track change

    // Media stream lists (for in-player audio/subtitle switching)
    std::vector<MediaStream> pendingPlayAudioStreams;
    std::vector<MediaStream> pendingPlaySubStreams;
    int pendingPlayAudioIdx = 0;   // currently-selected audio stream index (from API)
    int pendingPlaySubIdx   = -1;  // currently-selected sub stream index (-1 = none)

private:
    void clearPendingPlay();
    GRRLIB_ttfFont* font;
    GRRLIB_ttfFont* jpFont;
    GRRLIB_texImg*  cursorTex;
    GRRLIB_texImg*  ringTex;
    JellyfinClient& client;
    JellyfinAuth    auth;
    std::string     serverUrl;

    enum class State {
        LibsInit,     // render loading screen, then transition
        LibsLoad,     // blocking API call
        LibsReady,    // show library grid
        ItemsInit,    // render loading screen, then transition
        ItemsLoad,    // blocking API call
        ItemsReady,   // show items list
        PostersLoad,  // blocking: load poster images for current page
        PostersReady, // show poster grid
        SeasonsLoad,  // blocking: fetch seasons for a TV series
        SeasonsReady, // show season list
        EpisodesLoad, // blocking: fetch episodes for a season
        EpisodesReady,// show episode list
        DetailLoad,   // blocking: load full item metadata + large poster
        DetailReady,  // show item detail page
        ResumePrompt, // ask Continue / Start Over when playbackPositionTicks > 0
        MusicTracksLoad, // blocking: fetch audio tracks for a MusicAlbum
        MusicTracksReady,// show track list for an album
        CollectionsLoad,      // blocking: fetch BoxSet collections
        FavoritesLoad,        // blocking: fetch favourite movies
        MovieSuggestionsLoad, // blocking: fetch continue-watching + recently-added movies
        MovieSuggestionsReady,// show suggestions tab (two horizontal rows)
        TVSuggestionsLoad,    // blocking: fetch continue-watching episodes + recently-added series
        TVSuggestionsReady,   // show TV suggestions tab (two horizontal rows)
        TVUpcomingLoad,       // blocking: fetch upcoming (unaired) episodes
        TVUpcomingReady,      // show Upcoming tab (single horizontal row)
        MusicSuggestionsLoad, // blocking: fetch recently-added albums
        MusicSuggestionsReady,// show music suggestions tab (single card row)
        PlaylistsLoad,        // blocking: fetch playlists
        PlaylistsReady,       // show playlists list
        GlobalFavoritesLoad,  // blocking: fetch all-library favourites
        GlobalFavoritesReady, // show global favourites poster grid
        SearchInput,          // virtual keyboard for search query
        SearchLoad,           // blocking: search API call
        SearchReady,          // show search results
        SpecialsLoad,         // blocking: a film's or a series' special features
        SpecialsReady,        // show them (LibrarySpecials.cpp)
        ScenesLoad,           // blocking: a film's or an episode's chapters and their pictures
        ScenesReady,          // show them (LibraryScenes.cpp)
        GuideLoad,            // blocking: Live TV's channels and their programmes
        GuideReady,           // the TV guide (LibraryGuide.cpp)
        PhotoReady,           // a photo, the folder's others with Left / Right (LibraryPhotos.cpp)
        Error
    };
    State state = State::LibsInit;

    // Libraries
    std::vector<JellyfinLibrary> libraries;
    int  libSel = 0;
    bool  irMode  = false;
    float irLastX  = -1.0f;
    float irLastY  = -1.0f;

    // Items (list mode and poster mode share these)
    std::vector<JellyfinItem> items;
    int itemSel        = 0;
    int viewTop        = 0;
    int itemPage       = 0;
    int itemTotal      = 0;
    std::string currentLibId;
    std::string currentLibName;
    std::string currentLibType;  // collectionType of selected library
    bool posterMode    = false;   // true → poster grid; false → text list
    bool globFavMode   = false;   // true → loadPosters() targets GlobalFavoritesReady

    // Parent drilldown state (e.g. music artist → albums)
    std::string parentLibId;
    std::string parentLibName;
    int         parentItemPage   = 0;
    bool        inItemsDrilldown = false;

    // Loading: no spinner for the first LOADING_GRACE_MS (the previous
    // picture stays), then at least SPINNER_MIN_MS of it: no blinking.
    static const int LOADING_GRACE_MS = 150;
    static const int SPINNER_MIN_MS   = 300;
    unsigned long long loadingSince = 0;   // ms, 0: not loading
    unsigned long long spinnerSince = 0;   // ms, 0: no spinner shown
    bool loadingWait();                    // true: keep the previous picture

    std::string errMsg;
    std::string loggedErr;     /* last error written to the log */
    float       spinAngle = 0.0f;

    static const int ITEMS_PER_PAGE = 50;
    static const int ITEMS_VISIBLE  = 8;
    // Text list of a library (ItemsReady): thinner rows, no pages
    static const int LIST_ROWS  = 10;
    static const int LIST_ROW_H = 36;
    int listWidth() const;      // narrower when the cover panel is shown

    // Tile grid (3 columns)
    static const int TILE_COLS = 3;
    static const int TILE_W    = 190;
    static const int TILE_H    = 90;
    static const int TILE_GAP  = 15;
    static const int GRID_X    = 20;
    static const int GRID_Y    = 65;

    // Items list
    static const int ROW_H  = 46;
    static const int LIST_X = 40;
    static const int LIST_Y = 58;
    static const int LIST_W = 560;

    // Poster grid: 4 columns × 2 rows = 8 posters per page
    static const int POSTER_COLS     = 4;
    static const int POSTER_ROWS     = 2;
    static const int POSTER_VISIBLE  = 8;   // POSTER_COLS * POSTER_ROWS
    static const int POSTERS_PER_PAGE= 8;
    static const int POSTER_W        = 130;
    static const int POSTER_H        = 185;
    static const int POSTER_X0       = 15;
    static const int POSTER_Y0       = 50;
    static const int POSTER_STRIDE_X = 150; // POSTER_W + 20
    static const int POSTER_STRIDE_Y = 193; // POSTER_H + 8 (no title text below)
    // Page arrow buttons rendered to the right of the poster grid
    static const int ARROW_CX        = 617; // horizontal centre of arrow triangles
    static const int ARROW_UP_CY     = 143; // vertical centre — aligns with row 0
    static const int ARROW_DN_CY     = 335; // vertical centre — aligns with row 1
    static const int ARROW_HIT_R     = 17;  // hit-test radius (x and y)
    int posterSel = 0;
    GRRLIB_texImg* posterTextures[8] = {};
    std::string    posterLabels[8];   // pre-truncated display titles, built in loadPosters()

    // Item detail
    JellyfinItemDetail detail;
    GRRLIB_texImg*     detailTex  = nullptr; // large poster for detail view
    std::string        detailItemId;         // id of item being loaded/shown
    State              detailReturnState = State::PostersReady; // where B goes from detail
    bool               detailIsEpisode   = false; // true → use 16:9 thumbnail layout
    /* the page's picture is 16:9: an episode's, or a special feature's (a
     * trailer, a featurette...: Jellyfin draws them from the video) */
    bool detailWideThumb() const { return detailIsEpisode || detailReturnState == State::SpecialsReady; }
    std::vector<std::string> detailLines;    // pre-computed word-wrapped overview (built once)
    /* the whole overview, in a panel over the page (- or A on it) */
    static const int DETAIL_OV_LINES = 5, OV_PANEL_SIZE = 15, OV_PANEL_W = 500, OV_PANEL_ROWS = 13;
    std::vector<std::string> overviewAll;
    bool overviewCut   = false;   // the page shows only part of it
    bool overviewPanel = false;
    int  overviewTop   = 0;
    float detailOvX0 = 240, detailOvY0 = 0, detailOvY1 = 0;   // where the page draws it (pointer)
    std::vector<std::string> wrapText(const std::string& text, int size, float w, int maxLines);
    void renderOverviewPanel();
    int detailAudioSel = 0;  // index into detail.audioStreams
    int detailSubSel   = -1; // index into detail.subtitleStreams; -1 = off
    int detailFocusRow = 0;  // 0 = audio row focused, 1 = subtitle row focused, -1 = version
    int detailVersionSel = 0;  // index into detail.versions (several files)
    void selectVersion(int v); // its tracks in the audio / subtitle rows
    void selectDefaultTracks(int audioIndex, int subIndex);   // stream indexes, -1 none
    const std::string& detailSourceId() const;   // the version played
    int resumeSel      = 0;  // 0 = Continue, 1 = Start Over (used in ResumePrompt state)

    // TV show navigation
    std::string currentSeriesId;
    std::string currentSeriesName;
    std::vector<JellyfinSeason>  seasons;
    int seasonSel = 0;
    int seasonTop = 0;
    /* the seasons' posters (Posters and List + Posters views): seasonTex[i]
     * for seasons[i], the first SEASON_TEX_MAX; the series' poster for the
     * others, those without one and the Special Features tile */
    std::vector<GRRLIB_texImg*> seasonTex;
    GRRLIB_texImg* seriesPosterTex = nullptr;
    /* the series' page above its seasons: its poster (A: from the start),
     * its overview, genres, cast; Down to the seasons */
    JellyfinItemDetail       seriesDetail;
    std::vector<std::string> seriesLines;
    bool  seriesTop = true;        /* the overview focused */
    float seriesScrollK = 0;       /* 0 the overview, 1 the seasons */
    bool  startSeriesFromStart();
    void  drawSeriesOverview(ir_t& ir);
    void  drawSeasonsBody(ir_t& ir);
    static const int SEASON_TEX_MAX = 20;
    bool seasonGrid() const;
    GRRLIB_texImg* seasonPoster(int i) const;
    void freeSeasonPosters();
    std::string currentSeasonId;
    std::string currentSeasonName;
    std::vector<JellyfinEpisode> episodes;
    int episodeSel = 0;
    int episodeTop = 0;
    /* the Flix theme's episodes: a row of numbered tiles, the selected
     * one's card below (its overview wrapped once per selection) */
    float flixEpScroll = 0.0f;
    bool  flixEpScrollSet = false;
    std::vector<std::string> flixEpLines;
    int   flixEpLinesFor = -1;
    void  flixEpGeometry(float& base, float& sMin, float& sMax) const;
    float flixEpTarget() const;
    void  renderEpisodesFlix(ir_t& ir);
    bool  updateEpisodesFlix(ir_t& ir, bool aPressed);

    // Music track browsing
    std::string                       musicAlbumId;
    std::string                       musicAlbumName;
    std::string                       musicAlbumArtist;
    std::vector<JellyfinAudioItem>    musicTracks;
    int  musicTrackSel = 0;
    int  musicTrackTop = 0;
    static const int MUSIC_TRACKS_VISIBLE = 8;
    void loadMusicTracks();
    void clampMusicTrackScroll();

    // Continue Watching / Next Up (activity page)
    std::vector<JellyfinItem> continueItems;
    GRRLIB_texImg*            cwTextures[3]     = {};
    std::vector<JellyfinItem> nextUpItems;
    GRRLIB_texImg*            nextUpTextures[3]  = {};
    int  continueSel         = 0;
    int  nextUpSel           = 0;
    int  homePage            = 0; // 0=libs, 1=activity
    bool avatarFocus         = false; // grid home: the profile avatar, reached with Up
    /* the profile menu (A on the avatar): back, switch profile, settings,
     * WiiFin's menu */
    bool  profileMenu        = false;
    int   profileMenuSel     = 0;
    float profileMenuFocus[5] = {};
    void openProfileMenu();
    bool updateProfileMenu(ir_t& ir);
    void renderProfileMenu(ir_t& ir);
    int  actRow              = 0; // 0=CW row, 1=NextUp row (activity page)
    bool detailIsEpisodeHint = false;

    // Movie tabs (only active when currentLibType == "movies")
    int         movieTab          = 0;    // 0=Movies, 1=Collections, 2=Favorites, 3=Suggestions
    std::string movieLibId;               // root movies library id (preserved across BoxSet drilldown)
    bool        inBoxSetDrilldown = false;// true when inside a collection's movies

    // TV show tabs (only active when currentLibType == "tvshows")
    int         tvTab   = 0;    // 0=Series, 1=Suggestions, 2=Upcoming
    std::string tvLibId;         // root tvshows library id
    State       seasonsCallerState = State::PostersReady; // where B goes from season list
    /* the seasons opened with 2 from an episode's page: B goes back to that
     * page (its id, and where that page itself goes back to); "" otherwise */
    std::string seasonsBackToEpisode;
    State       seasonsBackEpisodeReturn = State::LibsReady;
    std::string seasonWant;   // the season to select once they are loaded (an episode's)
    /* an album of one song: played at once, not listed; back from it, the
     * albums again (not a list of one) */
    bool musicAutoPlay = false, musicAutoBack = false;

    // Music tabs (only active when currentLibType == "music")
    int         musicTab       = 0;     // 0 Albums, 1 Suggestions, 2 Artists, 3 Playlists, 4 Songs
    bool        musicOpening   = false; // the library just opened (Songs if no album)
    std::string musicLibId;             // root music library id
    bool        musicIsPlaylist = false;// true when MusicTracksLoad should use getPlaylistTracks

    // Movie suggestions tab data
    std::vector<JellyfinItem> movieContItems;          // continue-watching movies (up to 4)
    GRRLIB_texImg*            movieContTex[4]   = {};
    std::vector<JellyfinItem> movieRecentItems;        // recently-added movies (up to 8)
    GRRLIB_texImg*            movieRecentTex[8] = {};
    int movieSuggestRow     = 0; // 0=continue row, 1=recent row
    int movieSuggestContSel = 0; // selected column in continue row
    int movieSuggestRecSel  = 0; // selected column in recent row
    int movieSuggestContOff = 0; // horizontal scroll offset for continue row
    int movieSuggestRecOff  = 0; // horizontal scroll offset for recent row

    // TV suggestions tab data
    std::vector<JellyfinItem> tvContItems;             // continue-watching episodes (up to 4)
    GRRLIB_texImg*            tvContTex[4]   = {};
    std::vector<JellyfinItem> tvRecentItems;           // recently-added series (up to 8)
    GRRLIB_texImg*            tvRecentTex[8] = {};
    int tvSuggestRow     = 0;
    int tvSuggestContSel = 0;
    int tvSuggestRecSel  = 0;
    int tvSuggestContOff = 0;
    int tvSuggestRecOff  = 0;

    // TV upcoming tab data
    std::vector<JellyfinItem> tvUpcomingItems;         // upcoming episodes (up to 8)
    GRRLIB_texImg*            tvUpcomingTex[8] = {};
    int tvUpcomingSel = 0;
    int tvUpcomingOff = 0;

    // Music suggestions tab data (recently added albums)
    std::vector<JellyfinItem> musicRecentItems;        // recently added albums (up to 8)
    GRRLIB_texImg*            musicRecentTex[8] = {};
    int musicSuggestSel = 0;
    int musicSuggestOff = 0;
    static const int SUGG_VISIBLE = 4; // cards shown per row (4 × 130px + 3 × 20px gap = 580 fits in 640)
    // Pre-computed display strings for activity cards (built once at load time,
    // avoids per-frame Text::width truncation loops that drop frame rate)
    std::string cwDisplayMain[3], cwDisplaySub[3];
    std::string nuDisplayMain[3], nuDisplaySub[3];

    void loadLibraries();
    void loadContinueWatching();
    void loadNextUp();
    void buildActDisplayStrings(); // pre-compute truncated titles for activity cards
    void freeCWTextures();
    void freeNextUpTextures();
    void loadItems();
    void loadPosters();
    void loadDetail();
    void preparePlay(long long startTicks, const std::vector<JellyfinEpisode>* queue = nullptr);
    bool playChannel(const JellyfinItem& channel);   /* Live TV: straight to the player */
    bool startShuffle(const std::string& seasonId);   /* "" = whole series */
    /* 2 in music: an album or a playlist (its id), or every song of the
     * library ("": the server draws them), played shuffled */
    bool startMusicShuffle(const std::string& id, bool playlist);
    /* 2 in a music video library: clips drawn by the server, one after
     * the other like a shuffled series */
    bool startVideoShuffle();
    /* a playlist of videos (its list): from the one at index from, or all
     * of them shuffled, one after the other like a series' episodes */
    bool playPlaylistVideos(const std::vector<JellyfinAudioItem>& list, int from, bool shuffle);
    /* the music library's query for its tab (or an artist's albums) */
    std::string musicFilter() const;
    /* a film or series library's list (List views): its tab's titles */
    std::string listFilter() const;
    bool tabbedList() const;   /* that list shows the library's tabs */
    /* A on an album, a playlist, an artist or a song, in the list or the
     * grid (idx: its place there); true when a track starts */
    bool openMusicItem(const JellyfinItem& sel, int idx);
    void loadSeasons();
    void loadEpisodes();
    void loadMovieCollections();
    void loadMovieFavorites();
    void loadGlobalFavorites();
    void loadMovieSuggestions();
    void freeMovieSuggestions();
    void loadTVSuggestions();
    void freeTVSuggestions();
    void loadTVUpcoming();
    void freeTVUpcoming();
    void loadMusicSuggestions();
    void freeMusicSuggestions();
    void loadPlaylistsTab();
    void runWithLoading(std::function<void()> fn);
    void freePosters();
    void freeDetail();
    void drawCursor(ir_t& ir);
    void drawDetailView(ir_t& ir);
    void drawDetailRows(int x, int w, bool showFocus);
    /* the Flix theme's pages (the old video channels' layout): chosen
     * theme Flix, Christmas colours or not */
    static bool flixLayout();
    void drawDetailFlix(ir_t& ir);
    int   flixBtn = 0;             /* Flix page: 0 Play, 1 Favorite, -1 the rows */
    float flixBtnX = 0, flixBtnW = 0, flixPlayY = 0, flixFavY = 0;
    static const int FLIX_PLAY_H = 40, FLIX_FAV_H = 30;
    std::vector<std::string> flixOvLines;
    float flixOvW = -1.0f;
    int   flixOvN = -1;
    void clampScroll();
    void clampSeasonScroll();
    void clampEpisodeScroll();

    // Search
    std::string               searchQuery;
    std::vector<JellyfinItem> searchResults;
    int                       searchSel         = 0;
    int                       searchTop         = 0;
    State                     searchReturnState = State::LibsReady;
    static const int          SEARCH_VISIBLE    = 8;
    bool                      drilldownFromSearch = false; // true when ItemsReady/PostersReady was entered from search
    Keyboard                  searchKb;          // on-screen keyboard for search

    void performSearch();
    void clampSearchScroll();
    void renderSearchInput(ir_t& ir);
    void renderSearchResults(ir_t& ir);

    u32         colorForType(const std::string& type, bool selected);
    const char* labelForType(const std::string& type);

    // "Rows" home layout: carousel home (rows of posters) instead of the tile grid
    BrowseHome browse;                  // what to watch now
    BrowseHome catalog;                 // the "browse" page (libraries, A-Z, genres)
    ListFeed   feed;                    // ItemsReady: whole library, loaded as it scrolls
    int        listRestoreSel = -1;     // selection to restore after a drill-down
    unsigned long long letterFlashMs = 0; // letter jump feedback
    char       letterFlash = 0;
    std::string userName;
    bool       browsePage     = false;  // catalog shown instead of the home rows

    // Sort & filter of a film or series library's titles (2 in its list or
    // grid; LibrarySort.cpp): kept while the library stays open
    struct ListSort {
        int sort  = 0;    // 0 name, 1 year, 2 rating, 3 date added
        int genre = -1;   // index in sortGenres, -1 every genre
        int show  = 0;    // 0 all, 1 not watched, 2 watched, 3 favourites
        bool desc = false; // the order: name A-Z, the others newest / best first
    };
    ListSort    listSort;
    std::string listSortLib;            // the library listSort is for
    std::vector<JellyfinItem> sortGenres;   // its genres
    bool        sortPanel = false;
    int         sortRow   = 0;          // 0 sort, 1 genre, 2 show
    ListSort    sortEdit;               // the panel's choice, until A
    bool        seriesFavorite = false; // the open series (1 on its seasons)
    int         seriesSpecials = 0;     // its special features (a "season" row)

    // Special features (LibrarySpecials.cpp): of a film (2 on its page) or
    // a series (the last row of its seasons)
    std::vector<JellyfinItem> specials;
    std::vector<std::string>  specialsTypes;   // their kinds, in list order
    std::string specialsOfId, specialsOfName;  // the film / series
    State       specialsBack       = State::DetailReady;   // the film page, or the seasons
    State       specialsFilmReturn = State::ItemsReady;    // the film page's own way back
    int         specialsSel = 0, specialsTop = 0;
    int         specialsGroup = -1;    // folders: -1 the kinds, else the kind shown
    bool        specialsFolders() const;   // many of several kinds: a folder per kind
    void        openSpecials(const std::string& id, const std::string& name, State back);
    /* the Scenes (chapters) of the page's film or episode */
    std::vector<JellyfinChapter> scenes;
    std::vector<GRRLIB_texImg*>  sceneTex;
    int  sceneSel = 0, sceneTop = 0;
    void freeScenes();
    void loadScenes();
    bool updateScenes(ir_t& ir, bool aPressed);
    void renderScenes(ir_t& ir);
    /* Live TV's guide: rows the channels, the time across (LibraryGuide.cpp) */
    std::vector<JellyfinItem>              guideChannels;
    std::vector<std::vector<LiveProgram>>  guideProgs;     /* a row's, by start */
    std::vector<long long>                 guideFrom, guideTo;   /* fetched (UTC), per row */
    int       guideRow = 0, guideTop = 0, guideSel = -1;
    long long guideStart = 0;      /* the left edge, a half hour (UTC) */
    long long guideFocus = 0;      /* the time the selection keeps going up and down */
    bool      guideMore = false;   /* the full text of the programme selected */
    /* the programme after the one on now, per channel (the list) */
    std::vector<LiveProgram>               liveNext;
    void liveNextFetch();          /* for the channels of the list's first rows */
    static std::string liveClock(long long utc);   /* 21:30, 9:30 PM: on the Wii's clock */
    void freeGuide();
    void loadGuide();
    bool guideFetch();             /* the rows shown, over the time shown */
    void guidePick(long long at);  /* the selection: the programme at that time */
    bool updateGuide(ir_t& ir, bool aPressed);
    void renderGuide(ir_t& ir);
    /* the photos of a folder, one at a time (a slideshow with A) */
    std::vector<JellyfinItem> photos;
    int            photoSel = 0;
    GRRLIB_texImg* photoTex = nullptr;
    GRRLIB_texImg* photoPrevTex = nullptr;   /* fading out under the new one */
    u64            photoFadeAt = 0;
    bool           slideshow = false;
    u64            photoShownAt = 0;
    State          photoBack = State::ItemsReady;
    void openPhotos(const std::string& id, State back);
    void showPhoto(int i);
    void closePhotos();
    bool updatePhoto(ir_t& ir, bool aPressed);
    void renderPhoto(ir_t& ir);
    void        loadSpecials();
    bool        updateSpecials(ir_t& ir, bool aPressed);
    void        renderSpecials(ir_t& ir);
    std::vector<int> specialsShown() const;   // indexes of the rows (items or kinds)
    static const char* const SPECIALS_ROW;    // the seasons' "Special Features" row id
    /* 1: the item a favourite or not any more, on the server */
    void        toggleFavorite(const std::string& id, bool& favorite);
    /* +: watched or not any more (the home rows follow: next up...) */
    void        togglePlayed(const std::string& id, bool& played);
    bool        sortable() const;       // this list can be sorted
    std::string sortQuery() const;      // "&SortBy=...&GenreIds=...", "" by name
    std::string sortSummary() const;    // "Year · Drama", "" by name with no filter
    void        openSortPanel();
    void        updateSortPanel();
    void        renderSortPanel();
    bool       tracksFromHome = false;  // album opened from the carousel home
    bool       episodesFromHome = false; // season opened from the carousel home
    bool flixHome() const;
    /* The interface sounds: what is highlighted, which page or tab is
     * shown (compared before and after each frame's input) */
    unsigned focusKey() const;
    unsigned pageKey() const;
    static bool loadingState(State s);   /* a screen that only fetches */
    /* "Play on..." from the server (Remote): the items fetched, then the
     * music player or the video's page and playback; true = play it */
    bool startRemotePlay(const Remote::PlayRequest& r);
    bool updateState(ir_t& ir);
    void openItem(const JellyfinItem& it, State returnState);
    void openLibrary(int index);

    // One file per screen: input (true = leave / play) and drawing.
    // LibraryHome.cpp
    bool updateHome(ir_t& ir, bool aPressed);
    void renderHome(ir_t& ir);
    bool updateGlobalFavorites(ir_t& ir, bool aPressed);
    void renderGlobalFavorites(ir_t& ir);
    // LibraryItems.cpp
    bool updateItemList(ir_t& ir, bool aPressed);
    void renderItemList(ir_t& ir);
    State pageLoadState() const;   // the load of the current tab's page
    /* A tab of the bar on the screen (home or library), as -/+ reach it */
    void goToTab(int t);
    bool updatePosterGrid(ir_t& ir, bool aPressed);
    void renderPosterGrid(ir_t& ir);
    // LibraryShows.cpp
    bool updateSeasons(ir_t& ir, bool aPressed);
    void renderSeasons(ir_t& ir);
    bool updateEpisodes(ir_t& ir, bool aPressed);
    void renderEpisodes(ir_t& ir);
    // LibraryMusic.cpp
    bool updateMusicTracks(ir_t& ir, bool aPressed);
    void renderMusicTracks(ir_t& ir);
    // LibrarySuggestions.cpp
    static const int SG_X0  = 15;        // suggestion rows: first card
    static const int SG_CW  = POSTER_W;  // card width (130)
    static const int SG_CH  = 160;       // card height
    static const int SG_GAP = 20;        // 4 x 130 + 3 x 20 = 580 fits in 640
    /* the item of a suggestion row under the pointer, -1 none */
    int  suggestionHover(const ir_t& ir, int rowY, int off, int n) const;
    void drawSuggestionRow(ir_t& ir, int rowY, const std::vector<JellyfinItem>& list,
                           GRRLIB_texImg* const* texs, int off, int selIdx, bool rowActive,
                           bool preferSeries, bool showProgress);
    bool updateMovieSuggestions(ir_t& ir, bool aPressed);
    void renderMovieSuggestions(ir_t& ir);
    bool updateTVSuggestions(ir_t& ir, bool aPressed);
    void renderTVSuggestions(ir_t& ir);
    bool updateTVUpcoming(ir_t& ir, bool aPressed);
    void renderTVUpcoming(ir_t& ir);
    bool updateMusicSuggestions(ir_t& ir, bool aPressed);
    void renderMusicSuggestions(ir_t& ir);
    // LibraryDetail.cpp (and drawDetailView)
    bool updateDetail(ir_t& ir, bool aPressed);
    bool updateResumePrompt(ir_t& ir, bool aPressed);
    void renderResumePrompt();
    // LibrarySearch.cpp (and the search members above)
    bool updateSearchInput(ir_t& ir);
    bool updateSearchResults(ir_t& ir, bool aPressed);
};
