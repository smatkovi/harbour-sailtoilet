import QtQuick 2.0

// MainPage's StatusBanner notes as keyed showings. Not a visual item. The
// page binds the inputs; this object says which note is on screen (`text`)
// and remembers which showings were dismissed. Every candidate is a
// {key, text} pair.
//
// Priority: a local message first; then a live error; then the storage-reset
// notice, above the offline note because it explains why there are no saved
// results; then the saved-results note.
QtObject {
    id: root

    // ---- inputs, in priority order ---------------------------------------
    property string localText: ""          // 1. page-owned; Dismiss clears the source
    property string errorText: ""          // 2. ToiletSearch.lastErrorText; Dismiss calls dismissError()
    property int    resetCount: 0          // 3. ToiletSearch.storageResetCount (0 = never)
    property string resetText: ""          //    the qsTr literal, supplied by the page (lupdate context stays MainPage)
    property bool   savedActive: false     // 4. ToiletSearch.offlineResults && dataFetchedAtUtc > 0
    property var    savedFetchedAtUtc: 0   //    key component: a new fetch is a new showing
    property string savedText: ""          //    the age-bearing sentence; re-evaluates each minute, key does not

    // ---- derived -----------------------------------------------------------
    // Ordered candidates whose condition holds. Every entry has a non-empty key.
    readonly property var candidates: {
        var c = []
        if (localText !== "")             c.push({ "kind": "local", "key": "local",                     "text": localText })
        if (errorText !== "")             c.push({ "kind": "error", "key": "error",                     "text": errorText })
        if (resetCount > 0)               c.push({ "kind": "reset", "key": "reset:" + resetCount,       "text": resetText })
        if (savedActive)                  c.push({ "kind": "saved", "key": "saved:" + savedFetchedAtUtc, "text": savedText })
        return c
    }
    // Dismissed keys, pruned to the current candidate set (see onCandidatesChanged).
    property var _dismissed: ({})
    // Bumped by dismissCurrent()/prune so `current` re-evaluates; a var
    // property mutated in place does not notify by itself.
    property int _generation: 0

    readonly property var current: {
        // Reading _generation registers the dependency so dismissCurrent()'s
        // bump re-evaluates `current`. `g` is intentionally unused.
        var g = _generation
        for (var i = 0; i < candidates.length; ++i)
            if (!_dismissed[candidates[i].key]) return candidates[i]
        return null
    }
    readonly property string text: current ? current.text : ""
    readonly property string currentKind: current ? current.kind : ""

    // A dismissal lasts exactly as long as the showing it dismissed.
    onCandidatesChanged: {
        var live = {}
        for (var i = 0; i < candidates.length; ++i) live[candidates[i].key] = true
        // Collect first, delete after: deleting the key being visited by
        // for...in is not safe to rely on in Qt 5.6's V4 engine, where a
        // skipped key would leave a dismissed note hidden for good.
        var doomed = []
        for (var k in _dismissed) if (!live[k]) doomed.push(k)
        for (var j = 0; j < doomed.length; ++j) delete _dismissed[doomed[j]]
        if (doomed.length > 0) ++_generation
    }

    // Marks the showing on screen as dismissed and returns its kind so the
    // page can clear the source where one exists ("local", "error"), or ""
    // when nothing was showing.
    function dismissCurrent() {
        var c = current
        if (!c) return ""
        _dismissed[c.key] = true
        ++_generation
        return c.kind
    }
}
