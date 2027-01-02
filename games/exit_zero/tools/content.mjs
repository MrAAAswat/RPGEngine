// People, conversations and the story of Exit Zero (one-time builder; the JSON it writes is what the game keeps).
const SAY = (...lines) => ({ lines });
const set = f => ({ set_flag: f }), give = i => ({ give_item: i }), take = i => ({ take_item: i });
const has = i => ({ has_item: i }), flag = f => ({ flag: f }), no = f => ({ not_flag: f }), hasnt = i => ({ not: { has_item: i } });
const KEY = 'Service key', MAP = "Gu's map", PASS = "Player's pass";
export const items = [
  [401, 'Red arrow', 'RedArrow', 'A hand-painted arrow on enamel. The red has hardly faded.'], [402, 'Blue arrow', 'BlueArrow', "An enamel arrow, blue. There's a ring on it from somebody's coffee."],
  [403, 'Green arrow', 'GreenArrow', 'Behind the last pillar, face down in the dust: an enamel sign with a green arrow, painted by hand.'],
  [404, MAP, 'OldMap', "Gu's map of the station as it was. There's a cross on the third shutter in the north corridor."], [405, KEY, 'ServiceKey', "Shen's key, to a door that isn't on the plan any more."],
  [406, 'Business card', 'BusinessCard', 'IDE. HARBOUR INSURANCE. BLUE LINE OFFICE.'], [407, 'Erhu case', 'ErhuCase', "Hana's case. It's lighter than it looks."], [408, PASS, 'PlayersPass', 'A pass for the north corridor. "ERHU" is written where the name should be.'],
  [409, 'Hot coffee', 'HotCoffee', "A can of coffee, almost too hot to hold."], [410, 'Photograph', 'Photo', 'The two of you under the lantern. Somebody has a thumb in the corner.'],
].map(([id, name, tex, found]) => ({ id, name, texture: tex + '.png', shopTexture: tex + '.png', category: 'KEY_ITEMS', zIndex: 0.5, found: [found] }));

const person = (id, name, texture, dialogue, more = {}) => ({ id, name, texture, visualOffsetY: 0.0, zIndex: 0.8, dynamicZ: true, facing: 'Down', movement: { type: 'STILL' }, ...more, dialogue: typeof dialogue === 'string' ? dialogue : dialogue.map(d => Array.isArray(d) ? { lines: d } : d) });
const thing = (id, name, texture, h, dialogue, more = {}) => person(id, name, texture, dialogue, { visualOffsetY: ((h - 16) * 2 - 24) * 0.75, ...more });
const wander = (r = 2, s = 2.5) => ({ movement: { type: 'WANDER', wanderRadius: r, moveInterval: s } }), look = { movement: { type: 'LOOK_AROUND', moveInterval: 2.5 } };
const BEHIND = { visualOffsetY: -12.0 };   // a counter hides their legs
const RAISED = 48;   // drawn a cell higher than it stands
const wall = { dynamicZ: false, zIndex: 0.2 };
const shutter = [{ if: [has(MAP)], lines: ["There's a cross on Gu's map, on one of the shutters. It isn't this one."] }, ["A steel shutter. There are four of them along here, all alike.", "You'd need to know which."]];
export const npcs = [
  thing(100, 'Help point', 'HelpPoint', 32, 'helppoint'),
  person(101, 'Information clerk', 'Clerk', 'clerk', BEHIND),
  person(102, 'Old Gu', 'Gu', 'gu', { visibleIf: [{ not: { all: [flag('found_lin'), flag('arrows_hung')] } }] }),
  person(103, 'Shen', 'Shen', 'shen', { ...look, visibleIf: [{ not: { all: [flag('found_lin'), flag('told_shen')] } }] }),
  person(104, 'Tao under the cat clock', 'Tao', 'tao', { visibleIf: [no('tao_found')] }),
  person(105, 'Tao with his mother', 'Tao', [{ if: [flag('kept_taos_secret')], lines: ["Tao looks both ways.", "\"Three trains,\" he whispers. \"It was only three. Thanks.\""] }, ["\"The 14:06 was a new one,\" says Tao. \"It had the round lights.\""]], { visibleIf: [flag('tao_found'), { not: { all: [flag('found_lin'), flag('told_shen')] } }] }),
  person(106, 'Hana', 'Hana', 'hana', { looks: [{ if: [flag('erhu_back')], texture: 'Hana_Play' }] }),
  thing(107, 'Mr. Ide, asleep', 'IdeAsleep', 28, 'ide', { visibleIf: [no('erhu_found')] }),
  person(108, 'Mr. Ide, listening', 'Ide', [["\"I've missed the two o'clock,\" says Mr. Ide. \"And the three o'clock.\"", "\"There's one at four. I'm looking forward to missing it.\""]], { facing: 'Right', visibleIf: [flag('ide_invited'), flag('erhu_back'), no('found_lin')] }),
  person(109, 'Guard in the way', 'Guard', 'guard', { visibleIf: [no('corridor_open')] }),
  person(110, 'Guard aside', 'Guard', [{ if: [flag('found_lin')], lines: ["\"My father was right, then,\" says the guard.", "He looks along the corridor for a while. \"I'm off at eight,\" he says."] }, ["\"Mind the lamps,\" says the guard. \"Nobody's changed them, but they're still on.\""]], { visibleIf: [flag('corridor_open')] }),
  thing(111, 'First shutter', 'Shutter', 32, shutter), thing(112, 'Second shutter', 'Shutter', 32, shutter),
  thing(113, 'Third shutter', 'Shutter', 32, [
    { if: [has(MAP), has(KEY)], lines: ["The third from the left. This is the one with the cross.", "The key turns as if somebody had turned it yesterday. The shutter goes up on its own weight.", "Behind it there are bricks, and warm lamps, and a floor nobody has swept for thirty years."] },
    { if: [has(MAP)], lines: ["The third from the left. This is the one with the cross.", "It's locked. Somebody in this station must still have a key."] },
    { if: [has(KEY)], lines: ["A steel shutter. There are four of them along here, all alike, and Shen's key says nothing about which.", "Whoever painted the signs would know."] },
    ["A steel shutter. There are four of them along here, all alike.", "You'd need to know which. And you'd need a key."]], { visualOffsetY: ((32 - 16) * 2 - 24) * 0.75 + RAISED, visibleIf: [no('shutter_open')], then: [{ if: [has(MAP), has(KEY)], then: [set('shutter_open')] }] }),
  thing(114, 'Fourth shutter', 'Shutter', 32, shutter),
  person(115, 'Lin', 'Lin', 'lin'),
  thing(116, 'The wrong case', 'OpenCase', 20, [{ if: [has('Business card')], lines: ["A blue tie, folded by somebody who irons."] }, ["Forty business cards, very neat, and a blue tie.", "You take one of the cards. IDE. HARBOUR INSURANCE. BLUE LINE OFFICE."]], { visibleIf: [no('erhu_back')], then: [{ if: [hasnt('Business card')], then: [give('Business card')] }] }),
  person(117, 'Kiosk man', 'Kiosk', 'kiosk'),
  thing(118, 'Coffee machine', 'VendingCoffee', 32, 'coffee'),
  thing(119, 'Poster over a sign', 'TapedPoster', 20, 'poster', { ...wall, visibleIf: [no('red_arrow_found')] }),
  person(120, 'Train-spotter', 'Spotter', [{ if: [flag('tao_found')], lines: ["\"He got back to his mum? Good.\"", "\"He knew the bogies on the 14:06 by the sound. I had to look them up.\""] }, ["\"Shh. 14:06.\" The train-spotter writes something down.", "\"There was a boy here before, in a yellow cap. Watched three trains and said he had to get back under the clock.\"", "\"He went down through the mall. There's a clock there with ears.\""]], { facing: 'Up' }),
  person(121, 'Cleaner', 'Cleaner', [{ if: [flag('erhu_found')], lines: ["\"So it was his tie she had,\" says the cleaner. \"I thought it was a very plain sort of costume.\""] }, ["\"I do the lockers. I see everything, and I say nothing.\" She leans on her trolley.", "\"A man in gray put down his black case next to a girl's black case. Then his train was called, and he picked one up and ran.\"", "\"Blue Line. He was asleep before he'd sat down.\""]], wander(1, 3)),
  person(122, 'Auntie Bao', 'Bao', [{ if: [flag('found_lin')], lines: ["\"Two bowls,\" says Auntie Bao, before you've opened your mouth. \"I heard. Everybody's heard. Sit.\""] }, ["\"Lost? Sit. Everybody finds their way here. It's the smell.\"", "\"The Blue Line stairs are straight down from me. The hall is east, past the cat. The passages are west, and God help you.\"", "\"When I started, people came in at the front, with rain on them. There was a big red lantern.\""]]),
  person(123, 'Student', 'Student', [["\"I've come through here every day for two years,\" says the student.", "\"I know one way. If they close it I'll have to live here.\""]], { facing: 'Left' }),
  person(124, 'Man on his phone', 'Commuter', [["\"I'm at the exit,\" says the man on his phone. \"No, I'm at the exit.\"", "\"...Which one are you at?\""]], wander(3, 1.8)),
  person(125, 'Office worker', 'Office', [["\"Don't look at the ceiling signs,\" she says. \"Look at the stripe on the wall.\"", "\"Red wall, Red Line. Orange wall, back to the hall. It took me a year to notice.\""]], wander(3, 2)),
  person(126, 'Grandmother', 'Grandma', [{ if: [flag('found_lin')], lines: ["\"They've opened the front?\" She's already looking for her good shoes in her bag."] }, ["\"My husband used to wait for me at the front door,\" says the old woman. \"With an umbrella, whatever the weather.\"", "\"It's a wall now. I still slow down when I go past.\""]], { facing: 'Down' }),
  person(127, 'Tourist', 'Tourist', [["\"I have been to the cat clock four times,\" says the tourist.", "\"The first time it was on purpose.\""]], wander(2, 2.2)),
  person(128, 'Girl with headphones', 'Listener', [["She takes one side off. \"There's usually someone playing down here. By the Blue Line stairs.\"", "\"I only wear these so nobody talks to me about it.\""]], { facing: 'Down' }),
  person(129, 'Late man', 'Commuter', [["\"Is this Red?\" He looks at the red train. He looks at the red pillar.", "\"I just like somebody to say it.\""]], wander(2, 2)),
  thing(130, 'Red arrow, hung', 'RedArrowLeft', 16, [["Gu's red arrow, back on a wall. He's wiped it with his sleeve."]], { ...wall, visibleIf: [flag('arrows_hung')] }),
  thing(131, 'Blue arrow, hung', 'BlueArrow', 16, [["Gu's blue arrow. The ring from the coffee is still on it. It suits it."]], { ...wall, visibleIf: [flag('arrows_hung')] }),
  thing(132, 'Green arrow, hung', 'GreenArrow', 16, [["Gu's green arrow. The paint on the nail is still wet."]], { ...wall, visibleIf: [flag('arrows_hung')] }),
  thing(133, 'Exit 12', 'ExitStairs', 32, [["EXIT 12. City Library, Tax Office.", "It's raining up there, and there's nobody you know."]], wall),
  thing(134, 'Exit 31', 'ExitStairs', 32, [["EXIT 31. Harbour Tower, Night Market.", "Two hundred people are holding up their phones. None of them is Lin."]], wall),
  thing(135, 'Exit 7', 'ExitStairs', 32, [["EXIT 7. Exits 8 to 11.", "You read it again. That's what it says."]], wall),
  thing(136, 'Notice in the hall', 'NoticeBoard', 20, [["SANCHUAN MAIN. YOU ARE HERE.", "West: the mall, and the Blue Line. South: the Red Line. East: the passages, and the Green Line.", "North corridor: staff only."]], wall),
  thing(137, 'Notice in the mall', 'NoticeBoard', 20, [["LOWER MALL. East: the hall. South: the Blue Line. West: the passages.", "Under it somebody has written: \"Meet at the clock\", and somebody else: \"WHICH\"."]], wall),
  thing(138, 'Notice in the passages', 'NoticeBoard', 20, [["TRANSFER PASSAGES. Follow the line on the floor: red, blue, green.", "Orange goes to the hall. No line goes nowhere."]], wall),
  thing(139, 'Lucky cat', 'CatLucky', 20, [["The cat waves. It has waved at everybody, and it has meant it every time."]]),
  person(140, 'Gu at Exit 0', 'Gu', [["Old Gu is looking at the big 0 over the door.", "\"I did that one on a rope,\" he says. \"In the wind. Look at the edge on it.\""]], { facing: 'Up', visibleIf: [flag('found_lin'), flag('arrows_hung')] }),
  person(141, 'Shen at Exit 0', 'Shen', [["\"Eleven years of keys,\" says Shen, \"and I never once tried that one.\"", "\"He's asking if trains used to stop up here. I said we'd find out.\""]], { visibleIf: [flag('found_lin'), flag('told_shen')] }),
  person(142, 'Tao at Exit 0', 'Tao', [["\"This is a much better clock,\" says Tao. He's looking at the 0."]], { facing: 'Up', visibleIf: [flag('found_lin'), flag('told_shen')] }),
  person(143, 'Mr. Ide at Exit 0', 'Ide', [["\"I've never been outside at this time,\" says Mr. Ide. \"It goes orange. Did you know?\"", "He has bought a balloon-shaped cake, and doesn't seem sure how it happened."]], { visibleIf: [flag('found_lin'), flag('ide_invited')] }),
  person(145, 'Woman in a hurry', 'Office', [["\"Sorry. Sorry. Sorry,\" she says, to you, a pillar, and you again."]], wander(4, 0.9)),
  person(146, 'Man with a mask', 'Commuter', [["\"There used to be music down here,\" he says. \"I thought it came out of the ceiling.\""]], wander(3, 1.6)),
  person(147, 'Schoolgirl', 'Student', [["\"We've got a test on the station map,\" she says. \"It isn't a joke. Forty-three exits. It's most of geography.\""]], wander(2, 2)),
  person(148, 'Shopper', 'Grandma', [["\"I came in for batteries,\" says the shopper. She has four bags, and no batteries."]], wander(2, 2.6)),
  person(149, 'Boy listening', 'Listener', [["\"If you stand by the shutters up north you can feel a draught,\" he says. \"From where, though? It's all concrete behind there.\""]], wander(2, 3)),
  person(144, 'Woman on the platform', 'Office', [["\"If you've lost something, look on the last bench,\" she says. \"Everything on this line ends up asleep on the last bench.\""]], { facing: 'Down' }),
];

const ch = (text, goto, cond) => ({ text, ...(cond ? { if: cond } : {}), ...(goto ? { goto } : {}) });
const tree = (id, start, nodes) => ({ id, start: start.map(([node, ...cond]) => ({ ...(cond.length ? { if: cond } : {}), node })), nodes });
const node = (lines, more = {}) => ({ lines, ...more });
export const dialogues = [
  tree('clerk', [['after', flag('found_lin')], ['again', flag('met_clerk')], ['hello']], {
    hello: node(["\"Welcome to Sanchuan Main. Three lines, two hundred and six shops, forty-three exits.\"", "Exit 0? She runs a finger down her list. \"It starts at 1,\" she says. \"It's always started at 1.\"", "\"But you're the third person this year to ask me that. And there are people down here who go back further than my list.\""], { then: [set('met_clerk')], goto: 'ask' }),
    again: node(["\"Still down here?\" says the clerk. \"So am I. What do you need?\""], { goto: 'ask' }),
    ask: node(["She folds her hands on the counter."], { choices: [ch('Who remembers the old station?', 'gu'), ch('Who has keys?', 'shen'), ch("What's past the guard?", 'hana'), ch('How does anybody find their way?', 'signs'), ch("That's all. Thanks.")] }),
    gu: node(["\"Old Gu. He painted every sign in this place, before they were printed.\"", "\"Go down to the passages, on the east side, and find where the three colours cross. Look for the ladder.\""], { goto: 'ask' }),
    shen: node(["\"Shen, the night engineer. She's right there under the clock, and it isn't night.\"", "\"I think she's waiting for somebody. I think she's been waiting a while.\""], { goto: 'ask' }),
    hana: node(["\"The north corridor. Staff only, and players with a pass. Hana has one. The echo's good, apparently.\"", "\"She plays in the mall, by the Blue Line stairs. I can usually hear her from here. Not today.\""], { goto: 'ask' }),
    signs: node(["\"The stripe on the wall is the line you're heading for. Orange, with an H, brings you back to this hall.\"", "\"And there are yellow help points. They're very patient. They have to be.\""], { goto: 'ask' }),
    after: node(["\"Forty-four,\" says the clerk. She turns her list round to show you.", "She has written it in by hand, at the top, above the 1."]),
  }),
  tree('helppoint', [['done', flag('found_lin')], ['ask']], {
    ask: node(["The help point crackles. \"Where are you trying to go?\""], { choices: [
      ch('Who knows where Exit 0 is?', 'gu', [hasnt(MAP)]), ch('Who can open a locked shutter?', 'shen', [hasnt(KEY)]), ch('How do I get past the guard?', 'hana', [hasnt(PASS)]),
      ch('I have a map, a key and a pass.', 'ready', [has(MAP), has(KEY), has(PASS)]), ch('Nowhere. Sorry.')] }),
    gu: node(["\"An old man with a ladder, where the three colours cross in the passages. He'll want his painted arrows back.\"", "\"One's by the red trains, under a poster. One's on a counter in the mall. One's at the far end of the green platform, round behind.\""], { goto: 'ask' }),
    shen: node(["\"The engineer under the clock in the hall. She's lost her son. He'll be under the clock as well.\"", "There's a pause. \"We have two clocks,\" says the help point."], { goto: 'ask' }),
    hana: node(["\"With a player's pass. The player's by the Blue Line stairs in the mall, and she's got somebody else's case.\"", "\"Whoever has hers took it to the blue platform. Find out his name first. He's a heavy sleeper.\""], { goto: 'ask' }),
    ready: node(["\"Then what are you talking to me for?\" says the help point. \"Up to the hall. The north corridor. Third shutter.\"", "\"Tell us what it's like,\" it says."]),
    done: node(["\"What was it like?\" says the help point.", "You tell it. It takes a while. Nobody else presses the button."]),
  }),
  tree('gu', [['done', has(MAP)], ['all', flag('met_gu'), has('Red arrow'), has('Blue arrow'), has('Green arrow')], ['mine', has('Red arrow'), has('Blue arrow'), has('Green arrow')], ['again', flag('met_gu')], ['hello']], {
    hello: node(["An old man is holding a ladder with nobody on it.", "\"Exit 0? Of course there's an Exit 0,\" he says. \"It was the front door. I painted the arrows to it myself. Enamel. Three coats.\"", "\"Then they dug the mall, and moved the front round the side, and put printed signs on top of mine.\" He looks up at one. \"And now I can't find the way without them. Isn't that stupid?\""], { then: [set('met_gu')], goto: 'ask' }),
    again: node(["\"Any sign of my signs?\" says Old Gu. It isn't the first time he's said it."], { goto: 'ask' }),
    ask: node(["\"There are three left. A red, a blue and a green. Bring me those, and I'll draw you a map.\""], { choices: [ch('Where was the red one?', 'red', [hasnt('Red arrow')]), ch('Where was the blue one?', 'blue', [hasnt('Blue arrow')]), ch('Where was the green one?', 'green', [hasnt('Green arrow')]), ch("I'll look.")] }),
    red: node(["\"The red platform, at the end where nobody waits. There'll be a poster over it. They put a poster over everything.\""], { goto: 'ask' }),
    blue: node(["\"In the mall. It came down when they did the ceiling.\"", "\"It's a good flat piece of metal. Somebody will be using it for something.\""], { goto: 'ask' }),
    green: node(["\"The green platform, right along past the last pillar, where it goes round behind. They stopped building there one day and never said why.\""], { goto: 'ask' }),
    mine: node(["An old man is holding a ladder with nobody on it. He sees what you've got under your arm, and lets go of the ladder.", "\"Those are mine,\" he says. \"I mean, I painted those. I'm Gu. That's the way to the front door. Exit 0. Where did you find them?\""], { then: [set('met_gu')], goto: 'all' }),
    all: node(["He lays them out on the floor, red, blue, green, and turns each one a little, until they agree.", "\"There,\" he says. \"The north corridor. The third shutter. I must have walked past it ten thousand times.\" He draws it for you, with a cross.", "Then he looks at the arrows, and doesn't pick them up."], { then: [take('Red arrow'), take('Blue arrow'), take('Green arrow'), give(MAP)], choices: [ch('They should go back up.', 'hung'), ch("They're yours. Keep them.", 'kept')] }),
    hung: node(["\"Up? Where people can see?\" He already has one foot on the ladder.", "\"You go on. By the time you're in there, they'll be in front of you.\""], { then: [set('arrows_hung')] }),
    kept: node(["\"Mine,\" he says, to see how it sounds. He holds the red one against his chest like a hot-water bottle.", "\"Inside, keep to the lamps. The dark ways don't go anywhere. I never painted those.\""], { }),
    done: node(["\"The third shutter,\" says Old Gu. \"Not the second. The second was a broom cupboard.\""]),
  }),
  tree('shen', [['after', has(KEY)], ['reunion', flag('tao_found')], ['again', flag('met_shen')], ['hello']], {
    hello: node(["A woman in an orange vest is looking hard at everybody under about this height.", "\"My son. Tao. A yellow cap. I told him: if we get separated, meet me under the clock.\"", "\"I've been under the clock for forty minutes. He's never late. He's the only one of us who isn't.\""], { then: [set('met_shen')], goto: 'ask' }),
    again: node(["She hasn't moved. \"Under the clock,\" says Shen. \"That's what I told him.\""], { goto: 'ask' }),
    ask: node(["\"Have you seen him?\""], { choices: [ch('Is this the only clock?', 'clock'), ch('Would he come with a stranger?', 'word'), ch("I'll keep my eyes open.")] }),
    clock: node(["\"It's the clock,\" says Shen. She looks up at it. \"It's the only one I look at.\""], { goto: 'ask' }),
    word: node(["\"Good question. No. There's a word. Only family knows it.\"", "She looks at you for a moment, the way she'd look at a cable. Then she lowers her voice. \"Pineapple bun.\""], { then: [set('knows_the_word')], goto: 'ask' }),
    reunion: node(["Tao is telling her about a train. She has one hand flat on top of his cap, as if he might float off.", "\"He says he stood under the clock the whole time,\" says Shen. She looks at you. \"The whole time?\""], { choices: [ch('The whole time.', 'kept'), ch('He went to see the green trains first.', 'told')] }),
    kept: node(["\"Hm,\" says Shen.", "Tao looks at his shoes. Then he looks at you as if you were a train."], { then: [set('kept_taos_secret')], goto: 'key' }),
    told: node(["\"Of course he did,\" says Shen. \"So would I have.\"", "Tao stares at her. He hadn't known that about her."], { then: [set('told_shen')], goto: 'key' }),
    key: node(["\"Listen. If you need something opened, I've got keys to doors that aren't on the plan any more.\" She works one off the ring.", "\"This does the old shutters. Don't ask me which. Bring it back when you've seen what's there. Or don't.\""], { then: [give(KEY)] }),
    after: node(["\"There are two clocks,\" says Shen. \"I've worked here for eleven years.\""]),
  }),
  tree('tao', [['ask', flag('met_tao')], ['hello']], {
    hello: node(["A boy in a yellow cap is standing exactly under the cat clock.", "\"Mum said to meet under the clock,\" he says. \"I'm under the clock. I'm not allowed to go with people.\"", "He thinks about it. \"Unless they know the word.\""], { then: [set('met_tao')], goto: 'ask' }),
    ask: node(["\"What's the word?\""], { choices: [ch('Pineapple bun.', 'right', [flag('knows_the_word')]), ch('Please?', 'please'), ch('Abracadabra?', 'magic'), ch("I'll find out.")] }),
    please: node(["\"That's a good word,\" says Tao. \"It's not the word.\""], { goto: 'ask' }),
    magic: node(["He looks at you with real pity."], { goto: 'ask' }),
    right: node(["His shoulders come down by about ten centimetres.", "\"She's at the other clock, isn't she,\" says Tao. \"I know the way. I went to see the green trains before. Only three of them.\"", "\"Don't tell Mum,\" he says, and he's off, through everybody's knees."], { then: [set('tao_found')] }),
  }),
  tree('hana', [['playing', flag('erhu_back')], ['give', flag('met_hana'), has('Erhu case')], ['mine', has('Erhu case')], ['again', flag('met_hana')], ['hello']], {
    hello: node(["A musician is looking into an open case. There's no instrument in it.", "\"I put it down by the lockers for one minute,\" she says. \"Same size, same black. Somebody took mine and left me this.\"", "\"It's an erhu. Two strings. It was my grandmother's, and it's never liked anybody but us.\""], { then: [set('met_hana')], goto: 'ask' }),
    again: node(["\"No?\" says Hana. She taps a rhythm on the empty case."], { goto: 'ask' }),
    ask: node(["\"I can't play an office,\" she says."], { choices: [ch("What's in the case?", 'inside'), ch('You have a pass for the north corridor?', 'pass'), ch("I'll find it.")] }),
    inside: node(["\"Cards, and a tie. Have a look, it's there on the floor. It felt rude to.\""], { goto: 'ask' }),
    pass: node(["\"Best echo in the station. No people, but a very good echo.\"", "\"I'd lend it to you. I'd lend it to anybody who came back with my erhu.\""], { goto: 'ask' }),
    mine: node(["A musician is looking into an open case with no instrument in it. Then she's looking at the one on your back.", "\"That's mine,\" says Hana. \"That's my erhu. I put it down by the lockers for one minute.\""], { then: [set('met_hana')], goto: 'give' }),
    give: node(["She opens it before you've let go. She plucks one string, and winces, and then she smiles.", "\"He's carried it flat,\" she says. \"It's been asleep.\"", "\"I'm not going anywhere today. Take my pass. If the guard asks, you turn my pages.\" She's already tuning. \"I don't have any pages.\""], { then: [take('Erhu case'), set('erhu_back'), give(PASS)] }),
    playing: node(["Hana plays something slow. It sounds like somebody nearly saying something.", "People slow down as they go by. They think it's their own idea."]),
  }),
  tree('ide', [['card', has('Business card')], ['sleep']], {
    sleep: node(["A man in a gray suit is asleep, sitting up. There's a long black case beside him.", "\"...in the third quarter...\" he says, and sleeps on. He might wake up for his name. You don't know his name."]),
    card: node(["A man in a gray suit is asleep, sitting up. There's a long black case beside him."], { choices: [ch('Mr. Ide? Harbour Insurance?', 'wake'), ch('Let him sleep.')] }),
    wake: node(["\"Present!\" He's on his feet. He sees the card in your hand. Then he sees the case.", "\"This isn't... It was so light. I thought I was just having a good day.\"", "\"There's a girl who plays one of these, by the Blue Line stairs. I go the long way round every morning, to hear it.\" He goes red. \"Oh, no,\" he says."], { choices: [ch('Come and hear it now.', 'invite'), ch("I'll take it back to her.", 'alone')] }),
    invite: node(["\"I have a two o'clock,\" says Mr. Ide. He looks at the platform clock, and goes on looking at it, until it's five past.", "\"I'll wash my face,\" he says. \"You take it. I'd drop it.\""], { then: [set('ide_invited'), set('erhu_found'), give('Erhu case')] }),
    alone: node(["\"Tell her... no. Tell her it was in good hands,\" says Mr. Ide. \"They were asleep. But they were good.\"", "He runs for a train. It isn't his, but he gets it."], { then: [set('erhu_found'), give('Erhu case')] }),
  }),
  tree('guard', [['pass', has(PASS)], ['no']], {
    no: node(["\"North corridor. Staff only,\" says the guard. \"And players, if they've got a pass.\""], { choices: [ch("I'm looking for Exit 0.", 'father'), ch('All right.')] }),
    father: node(["\"So was my father,\" says the guard. \"Every Sunday. He said it was the best door in the city.\"", "He looks sorry. \"It's still staff only.\""]),
    pass: node(["\"That's Hana's pass.\" He looks at you, and at the pass. \"And you'd be...\"", "You turn her pages.", "\"She doesn't have any pages,\" says the guard. He thinks about this for exactly as long as he has to, and steps aside."], { then: [set('corridor_open')] }),
  }),
  tree('kiosk', [['traded', has('Blue arrow')], ['traded', has(MAP)], ['trade', has('Hot coffee')], ['waiting', flag('kiosk_wants_coffee')], ['hello']], {
    hello: node(["\"Magazines, gum, umbrellas. Is it raining? I've been down here since five.\"", "His change is lying on an old enamel sign. There's a blue arrow on it, painted by hand."], { choices: [ch('Could I have that sign?', 'swap'), ch('Just looking.')] }),
    swap: node(["\"My change tray? It's a good tray.\" He yawns so far that you can see it's true about five o'clock.", "\"Swap you for a coffee. A hot one. There's one machine that does them, in the passages, down a way that doesn't go anywhere. I can't leave the till.\""], { then: [set('kiosk_wants_coffee')] }),
    waiting: node(["\"Hot,\" says the kiosk man, with his eyes shut. \"In the passages. North side. It hums.\""]),
    trade: node(["He smells it before he sees it. \"Is that hot?\""], { choices: [ch("It's yours, for the sign.", 'done'), ch("It's mine.")] }),
    done: node(["He tips his change into his cap and gives you the sign, still warm from the till.", "\"Everything points somewhere,\" he says to the coffee."], { then: [take('Hot coffee'), give('Blue arrow')] }),
    traded: node(["\"Magazines, gum, umbrellas,\" says the kiosk man, wide awake. \"It IS raining. I asked somebody.\""]),
  }),
  tree('coffee', [['empty', has('Hot coffee')], ['empty', has('Blue arrow')], ['empty', has(MAP)], ['ask']], {
    ask: node(["A brown machine hums to itself at the end of a way that doesn't go anywhere. HOT, it says. There's a coin in the slot already."], { choices: [ch('Press the button.', 'drop'), ch('Leave it.')] }),
    drop: node(["It falls with a bang they must have heard on the blue platform."], { then: [give('Hot coffee')] }),
    empty: node(["SOLD OUT, says the machine. It sounds proud of it."]),
  }),
  tree('poster', [['ask']], {
    ask: node(["MIND THE GAP, says a poster. One corner has come away from the wall. There's something hard underneath."], { choices: [ch('Peel it off.', 'peel'), ch('Mind the gap.')] }),
    peel: node(["Under the poster there's another sign, an old one, enamel. A red arrow, painted by hand. You can see where the brush turned.", "It comes off the wall as if it had been waiting to be asked."], { then: [set('red_arrow_found'), give('Red arrow')] }),
  }),
  tree('lin', [['after', flag('found_lin')], ['hello']], {
    hello: node(["\"You took your time,\" says Lin. She's under the lantern, exactly where she said she'd be."], { choices: [ch("There is no Exit 0. Everybody said so.", 'said'), ch("You could have said \"the big lantern\".", 'lantern')] }),
    said: node(["\"And here you are,\" says Lin."], { goto: 'home' }),
    lantern: node(["\"I said Exit 0,\" says Lin. \"It's written on it.\" It is written on it."], { goto: 'home' }),
    home: node(["\"Grandpa used to meet me here. I come in by the side gate, over there. I thought you'd be ten minutes.\"", "She looks past you, at the open door, and the warm light in it. \"How did you get that open?\"", "So you tell her. About the arrows, and the two clocks, and the wrong case. It gets dark while you're telling it, and the lantern comes on, and people start to come up the stairs."], { then: [set('found_lin'), give('Photograph'), { warp: 'Plaza 23 15' }, { say: ["EXIT ZERO", "Thank you for getting lost. The station is still open, if you'd like to walk around in it. Talk to Lin when you're hungry."] }] }),
    after: node(["\"Forty-four exits,\" says Lin. \"I've counted. You only ever need the one.\"", "\"Noodles?\" she says."], { choices: [{ text: 'Noodles.', then: [{ ending: 'noodles' }] }, ch('In a minute.', 'minute')] }),
    minute: node(["\"I'll be under the lantern,\" says Lin."]),
  }),
];

export const triggers = [
  { id: 'lins_message', on: 'MapEntered', map: 'RedPlatform', once: true, then: [{ say: ["Sanchuan Main. Everybody gets off, and everybody seems to know where they're going.", "There's a message from your sister. \"I'm at Exit 0, under the lantern. Don't look at the map. Ask people! - Lin\"", "You look at the map. The exits go from 1 to 43."] }] },
  { id: 'first_crossing', on: 'ZoneEntered', zone: 'the_crossing', once: true, then: [{ say: "Three lines run together on the floor here: red, blue, green. Whoever painted them had a steady hand." }] },
  { id: 'first_old_part', on: 'MapEntered', map: 'OldPassage', once: true, then: [{ say: ["It's quiet. You hadn't noticed how loud the station was.", "The lamps are on. The tiles on the floor are worn in the middle, where people used to walk."] }] },
  { id: 'first_plaza', on: 'MapEntered', map: 'Plaza', once: true, then: [{ say: ["Air.", "It's evening. Behind you, over the door, there's an enormous 0."] }] },
];
export const zones = [{ id: 'the_crossing', map: 'Passages', x: 30, y: 20, w: 8, h: 7 }];
// A page that says one thing if the player chose something, and another if not.
const either = (chose, lines, others) => ({ if: [flag(chose)], lines, else: others });
const CHOICES = ['kept_taos_secret', 'told_shen', 'ide_invited', 'arrows_hung'];   // one side of each is meant to be missed
const s = (id, quest, title, about, when, after = [], ends) => ({ id, quest, title, about, ...(after.length ? { after } : {}), when, ...(ends ? { ends: true } : {}) });
export const story = { quests: [{ id: 'exit_zero', title: 'Exit 0', main: true }, { id: 'the_painters_arrows', title: "The painter's arrows" }, { id: 'two_clocks', title: 'Two clocks' }, { id: 'the_wrong_case', title: 'The wrong case' }],
  situations: [
    s('past_the_guard', 'exit_zero', 'Past the guard', "The guard lets the player into the north corridor with Hana's pass.", [flag('corridor_open')], ['erhu_returned']),
    s('the_third_shutter', 'exit_zero', 'The third shutter', "Gu's map says which shutter, Shen's key opens it.", [flag('shutter_open')], ['past_the_guard', 'map_drawn', 'key_given']),
    s('under_the_lantern', 'exit_zero', 'Under the lantern', 'The player finds Lin at Exit 0.', [flag('found_lin')], ['the_third_shutter'], true),
    s('gu_met', 'the_painters_arrows', 'The ladder with nobody on it', 'Old Gu asks for his three arrows.', [flag('met_gu')]),
    s('map_drawn', 'the_painters_arrows', 'A map with a cross', 'The three arrows are back with Gu. They can be found before he asks for them.', [has(MAP)], [], true),
    s('shen_met', 'two_clocks', 'Under the clock', 'Shen is waiting for Tao under the clock in the hall.', [flag('met_shen')]),
    s('tao_sent_back', 'two_clocks', 'Pineapple bun', 'Tao hears the word and runs back to the other clock.', [flag('tao_found')], ['shen_met']),
    s('key_given', 'two_clocks', 'A key without a door', 'Shen gives the player her key to the old shutters.', [has(KEY)], ['tao_sent_back'], true),
    s('ide_named', 'the_wrong_case', 'Forty cards and a tie', 'The wrong case has a name in it.', [has('Business card')]),
    s('erhu_returned', 'the_wrong_case', 'Two strings', 'Hana has her erhu back and lends her pass.', [flag('erhu_back')], ['ide_named'], true),
  ],
  flags: Object.fromEntries([['met_clerk', 'Has spoken to the information clerk'], ['met_gu', 'Old Gu has asked for his arrows', 'gu_met'], ['met_shen', 'Shen has asked about Tao', 'shen_met'], ['met_tao', 'Has spoken to Tao under the cat clock'], ['met_hana', 'Hana has told about her case'], ['knows_the_word', 'Shen has said the family word'], ['tao_found', 'Tao is back with his mother', 'tao_sent_back'], ['kept_taos_secret', "Didn't tell Shen about the green trains"], ['told_shen', 'Told Shen about the green trains; they come to Exit 0'], ['erhu_found', 'Mr. Ide has given up the case'], ['ide_invited', 'Mr. Ide comes to hear Hana, and to Exit 0'], ['erhu_back', 'Hana has her erhu back', 'erhu_returned'], ['red_arrow_found', 'The poster on the red platform is off'], ['kiosk_wants_coffee', 'The kiosk man has offered the swap'], ['arrows_hung', 'Gu hangs his arrows in the old passage, and comes to Exit 0'], ['corridor_open', 'The guard has stepped aside', 'past_the_guard'], ['shutter_open', 'The third shutter is up', 'the_third_shutter'], ['found_lin', 'The end: Lin is found', 'under_the_lantern']].map(([k, about, situation]) => [k, { about, ...(situation ? { situation } : {}), ...(CHOICES.includes(k) ? { choice: true } : {}) }])),
  endings: [{ id: 'noodles', title: 'Exit 0', pages: [
    { lines: ["Auntie Bao has kept two stools. Lin has what you're having.", "She wants to hear it all again, from the beginning, and then what happened to everybody."] },
    either('arrows_hung', ["Old Gu's arrows hang in the old passage, red, blue and green.", "On Sundays he goes up the ladder and wipes them.", "People ask him the way. He points at the wall."],
      ["Old Gu has his arrows at home, over the kitchen table.", "They agree with each other, and they point at the fridge.", "In the old passage, people still stop and look for an arrow."]),
    either('told_shen', ["Shen and Tao have agreed on a clock.", "On Saturdays they go to see the green trains. She brings the buns."],
      ["Tao is never late any more. Shen thinks it was the clock.", "The time of every green train is in the back of his maths book, very small.", "You've said nothing."]),
    either('ide_invited', ["Mr. Ide takes the two o'clock from the Blue Line stairs, by telephone.", "If it goes quiet, they've learned to wait. It's only the erhu."],
      ["Mr. Ide has written his name on his case, and is asleep beside it.", "Two floors up, Hana is playing. He's going to miss it."]),
    { lines: ["Lin finishes her bowl, and then yours.", "\"Right,\" she says. \"Which way is out?\""] },
  ] }] };
