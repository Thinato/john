# the player's rating (#136): with the rating on and a rating for the instrument, list_songs shows it and each song's
# challenge, analyze_song the challenge and the expected score
printf '{"rating": true, "onboarded": true}' > "$JOHN_HOME/settings.json"
printf '{"ratings": {"whistle": {"r": 1000, "rd": 90, "lastDay": "2026-12-08", "history": []}}}' > "$JOHN_HOME/progress.json"
call reel '"method":"tools/call","params":{"name":"import_abc","arguments":{"abc":"X:1\nT:Smoke Reel\nM:4/4\nL:1/8\nK:D\nA2FA A2dB|A4 d4|]"}}'
call list '"method":"tools/call","params":{"name":"list_songs","arguments":{}}'
expect 'Your rating on the D whistle: 1000 (Player)'
expect 'D whistle): fits as written, rating [0-9][0-9]*, \(Easy for you\|Your level\|Challenge\|Too hard\)'
call analyze '"method":"tools/call","params":{"name":"analyze_song","arguments":{"id":"smoke-reel"}}'
expect 'Difficulty: [0-9][0-9]* on the D whistle'
expect '\(Easy for you\|Your level\|Challenge\|Too hard\), about [0-9][0-9]*% expected (your rating 1000)'
call violin '"method":"tools/call","params":{"name":"list_songs","arguments":{"instrument":"violin"}}'
refute 'Your rating'
