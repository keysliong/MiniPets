/*
 *  MiniPets — тексты интерфейса и фразы на трёх языках:
 *  русский (ru), английский (en), польский (pl).
 *
 *  Строки интерфейса — в kLang[язык].s[S_...].
 *  Фразы по умолчанию, реплики при броске/приземлении, характеры и диалоги —
 *  там же. Свои фразы и диалоги пользователь пишет в words*.txt / dialogs*.txt.
 *
 *  В репликах можно писать {me} — имя того, кто говорит, и {you} — имя собеседника.
 */

#ifndef MINIPETS_LANG_H
#define MINIPETS_LANG_H

enum { LANG_RU = 0, LANG_EN = 1, LANG_PL = 2, LANG_N = 3 };

enum {
    S_SETTINGS_WINDOW,
    S_TAB_PETS, S_TAB_PET, S_TAB_APP,
    S_CARD_PET, S_CARD_LOOK, S_CARD_MOVE, S_CARD_PHRASES, S_CARD_SYSTEM, S_CARD_STYLE, S_CARD_TALK, S_CARD_ABOUT,
    S_SL_SIZE, S_SL_SPEED, S_SL_JUMP, S_SL_GRAVITY, S_SL_BOUNCE, S_SL_EVERY, S_SL_FOR, S_SL_OPACITY, S_SL_BUBBLE,
    S_UNIT_PX, S_UNIT_PXS, S_UNIT_PXS2, S_UNIT_SEC,
    S_CK_FRAME, S_CK_FRAME_H, S_CK_TURN, S_CK_TURN_H, S_CK_TOPMOST, S_CK_AUTOSTART,
    S_CK_DYNCOLOR, S_CK_DYNCOLOR_H, S_CK_TALK, S_CK_TALK_H, S_CK_FSHIDE, S_CK_FSHIDE_H, S_CK_HATS, S_CK_HATS_H, S_MI_FEED,
    S_FONT, S_LANGUAGE, S_PERSONA, S_NAME,
    S_PERSONA_0, S_PERSONA_1, S_PERSONA_2, S_PERSONA_3,
    S_SUB_ONE, S_SUB_MANY,
    S_BUILTIN_PET, S_YOUR_PET, S_DROP_HINT, S_AUTOSAVE,
    S_BTN_PHOTO, S_BTN_WORDS, S_BTN_RESET, S_BTN_DONE, S_BTN_DIALOGS, S_BTN_ADD, S_BTN_REMOVE, S_BTN_SETUP,
    S_ADD_PET, S_PETS_HINT, S_PETS_FULL, S_ABOUT,
    S_MI_SAY, S_MI_NEWPET, S_MI_MYPETS, S_MI_PHOTO, S_MI_WORDS, S_MI_SETTINGS, S_MI_PAUSE, S_MI_RESUME,
    S_MI_REMOVE, S_MI_EXIT, S_MI_EXIT_ALL,
    S_PH_RESET, S_PH_FONT, S_PH_PHOTO_OK, S_PH_HELLO_ME, S_PH_NOT_IMAGE, S_PH_TOO_MANY, S_PH_NEWBIE,
    S_PH_PREVIEW, S_PH_FIRST, S_PH_ITS_ME, S_PH_LANG, S_PH_NAME, S_PH_BUMP, S_PH_HIT, S_PH_PERSONA, S_PH_BUBBLE, S_PH_FED, S_PH_HUNGRY, S_PH_HUNGRY2, S_PH_SCARED, S_PH_XMAS, S_PH_HALLOWEEN,
    S_PH_PAT, S_PH_EAT, S_PH_VOL_UP, S_PH_VOL_DOWN, S_PH_AWAY, S_PH_BACK,
    S_PH_PAT2, S_PH_EAT2, S_PH_ZZZ, S_PH_YAWN, S_PH_MORNING, S_PH_WOKE, S_PH_BALL, S_PH_KICK,
    S_CK_SLEEP, S_CK_SLEEP_H, S_MI_REMIND, S_MI_BALL, S_REMIND_DEFAULT,
    S_CK_NAME_0, S_CK_NAME_1, S_CK_NAME_2, S_CK_NAME_3, S_CK_NAME_4, S_CK_NAME_5,
    S_CK_PHRASE_0, S_CK_PHRASE_1, S_CK_PHRASE_2, S_CK_PHRASE_3, S_CK_PHRASE_4, S_CK_PHRASE_5,
    S_OFN_FILTER, S_OFN_TITLE, S_ERR_WINDOW,
    S_COUNT
};

#define NPERSONA 4
#define LIST(a) a, (int)(sizeof(a) / sizeof(a[0]))

typedef struct {
    const wchar_t *code;            /* ru / en / pl */
    const wchar_t *title;           /* название языка на самом языке */
    const wchar_t *s[S_COUNT];
    const wchar_t **words;   int nWords;
    const wchar_t **thrown;  int nThrown;
    const wchar_t **landed;  int nLanded;
    const wchar_t **react;   int nReact;
    const wchar_t **persona[NPERSONA]; int nPersona[NPERSONA];
    const wchar_t *names[8];        /* имена новых питомцев */
    const wchar_t *dialogs;         /* содержимое dialogs*.txt по умолчанию */
    const wchar_t *wordsFile;       /* имя файла фраз */
    const wchar_t *dialogsFile;     /* имя файла диалогов */
} LangPack;

/* ================================================================== */
/*  Русский                                                            */
/* ================================================================== */

static const wchar_t *ru_words[] = {
    L"Прыг-скок!", L"Я тут!", L"Погладь меня!", L"Ещё прыжок?", L"Я тебя вижу",
    L"Не забыл про меня?", L"Ого, высота!", L"Дай печеньку", L"Я на страже!", L"Батут!",
    L"Лети-и-и!", L"Ты лучший!", L"Отдохни чуть-чуть", L"Хорошего дня!", L"Мяу!",
    L"Уи-и!", L"Я лёгкий как пёрышко", L"Я рядом", L"Поймай меня!", L"Хлоп-хлоп!",
    L"Вжух!", L"Обнимаю!", L"Перерыв?", L"Круто выглядишь", L"Плюх!", L"Я живой!",
    L"Пип-пип", L"Тут уютно", L"Пойдём пить чай?",
    L"Ну и что?", L"Я не толстый, я пухлый", L"Прыгаю лучше тебя", L"Опять работа?",
    L"Я тут главный", L"Скинь мем", L"Погнали!", L"Ты почему не спишь?", L"Кто тут босс? Я.",
    L"Это фиаско, братан", L"Агонь!", L"Краш!", L"Вайб!", L"Сигма", L"Изи", L"Топчик",
    L"Бро, ты чего?", L"Погоди, подгружаюсь", L"Ладно, уговорил", L"Норм", L"Жиза", L"Ору",
    L"Пушка", L"Сойдёт", L"У меня лапки", L"Не трогай, я занят", L"Тебе не понять",
    L"Кто здесь?", L"Скучно...",
    L"Часики-часики!", L"Кто ждал? Я ждал!", L"Панель задач тёплая", L"Я тут живу без съёма",
    L"Лови волну!", L"Меня видно? А теперь?", L"Курсор сегодня свежий", L"Пиксели пахнут вкусно",
    L"Щас бы в облачко", L"Я твой личный талисман", L"Полчаса прыгать не вредно",
    L"Салют из лапок", L"Вертикально!", L"Мой счёт прыжков: очень много",
};
static const wchar_t *ru_thrown[] = { L"Уи-и-и-и!", L"А-а-а-а!", L"Лечу-у!", L"Полегче!", L"Вжу-у-ух!", L"Я птица!",
    L"Салют!", L"Полёт нормальный!", L"Гравитация, подождиии!" };
static const wchar_t *ru_landed[] = { L"Ай!", L"Плюх!", L"Голова кружится...", L"Ещё раз!", L"Мягкая посадка", L"Уф...",
    L"На все лапки!", L"Как барабан — тар-ар-ар!", L"Каждый. Вот. Так." };
static const wchar_t *ru_react[] = {
    L"{you}, ты как, живой?", L"Ахаха!", L"Вот это полёт!", L"Эй, полегче с {you}!", L"Больно же!",
    L"Красиво летел", L"Ещё раз, ещё!", L"{you}, не ушибся?",
    L"{you}, с тебя прыжок!", L"Это я так его поставил!", L"Не пугай меня так, {you}!", L"Спортсменка... то есть {you}!",
};
static const wchar_t *ru_p0[] = { L"Какой чудесный день!", L"Обожаю прыгать!", L"Ты сегодня супер!", L"Ура-а-а!", L"Улыбнись :)", L"Жизнь прекрасна!",
    L"Пляшем!", L"Я в ударе сегодня!", L"Со мной весело, проверено!" };
static const wchar_t *ru_p1[] = { L"Опять ты...", L"Не мешай.", L"Всё не так.", L"Хмф.", L"Мне и тут плохо", L"Кто это придумал?",
    L"Смех один.", L"Хватит уже прыгать.", L"Я смотрю на тебя. Молча." };
static const wchar_t *ru_p2[] = { L"Zzz...", L"Ещё пять минуточек...", L"*зевает*", L"Где моя подушка?", L"Я не сплю. Почти.", L"Спокойной ночи...",
    L"*мурлычет во сне*", L"Сны про печеньки...", L"Тише, я на свидании с подушкой" };
static const wchar_t *ru_p3[] = { L"Погнали-погнали!", L"Не могу сидеть!", L"Быстрее!", L"Ещё! Ещё! Ещё!", L"Я везде!", L"Догони меня!",
    L"Энергия 300 процентов!", L"Прыг-скок-бумс!", L"Стоять на месте — не по мне!" };

static const wchar_t *ru_dialogs =
    L"# Диалоги питомцев. Каждый диалог — блок строк, между диалогами пустая строка.\n"
    L"# Реплики говорят по очереди: первый питомец, второй, снова первый...\n"
    L"# {me} — имя того, кто говорит, {you} — имя собеседника.\n"
    L"# Строки с # — комментарии. Файл можно править, программа подхватит сама.\n"
    L"\n"
    L"Привет, {you}!\nО, {you}, привет!\nКак ты?\nПрыгаю потихоньку\n"
    L"\n"
    L"Привет!\nО, привет! Ты кто?\nЯ {me}. Будем дружить?\nДавай! А я {me}\n"
    L"\n"
    L"Как дела?\nНорм. Прыгаю.\nЯ тоже прыгаю!\nВсё, мы лучшие друзья\n"
    L"\n"
    L"Ты видел, что он там делает?\nОпять работает...\nМожет, отвлечём его?\nПогнали прыгать!\n"
    L"\n"
    L"Скучно...\nДавай наперегонки?\nТы всё равно проиграешь\nПосмотрим, {you}!\n"
    L"\n"
    L"Это моя панель задач!\nНет, моя!\nЛадно, давай пополам\nДоговорились\n"
    L"\n"
    L"Хочешь печеньку?\nА у тебя есть?\nНет...\nЭх, {you}...\n"
    L"\n"
    L"Тсс... он на нас смотрит\nДелай вид, что ты иконка\nЯ иконка. Я иконка.\n"
    L"\n"
    L"Какой сегодня вайб?\nСигма-вайб\nИзи\n"
    L"\n"
    L"Слушай, а мы настоящие?\nНе знаю. Но прыгаем по-настоящему!\nУже неплохо\n"
    L"\n"
    L"Кто тут босс?\nЯ босс!\nНет, я!\nЛадно, оба боссы\n"
    L"\n"
    L"Скинь мем\nНе могу, у меня лапки\nУ меня тоже...\n"
    L"\n"
    L"Пошли пить чай?\nС печеньками?\nКонечно!\nУже бегу, {you}!\n"
    L"\n"
    L"{you}, а тебе идёт это имя\nСпасибо! А тебе твоё, {you}\nМы милые\n"
    L"\n"
    L"Есть хочется...\nТоже\nА у меня уже обед\nПанель задач — не обед\n"
    L"\n"
    L"Скучно прыгать одному\nТогда скучай вдвоём!\nЭто как?\nОбнимемся!\n"
    L"\n"
    L"{me}, расскажи анекдот\nПочему я пухлый?\nПочему?\nПотому что меня кормят!\n"
    L"\n"
    L"Я чуть не упал с экрана\nА я тебя поймал\nТы не мог, у тебя лапки\nЗато сердце большое\n"
    L"\n"
    L"А если ночью мы оживаем?\nМы и днём живые\nВ каком смысле?\nТак прыгай выше\n"
    L"\n"
    L"Я новый курсор видел\nИ как он?\nКруглый и блестящий\nКак ты, только быстрее\n"
    L"\n"
    L"Погладь меня — понравится\nЯ сам себя погладить не могу\nУстрой прыжковый массаж\nОй, приятно\n"
    L"\n"
    L"У меня теперь характер ворчун\nПоздравляю...\nАга, всё бесит\nС возвращением, {you}\n"
    L"\n"
    L"Батут на панели задач?\nЕсть! Это я после прыжка\nПродаётся?\nЗа печеньку с кремом!\n"
    L"\n"
    L"А где печеньки?\nСъел...\nВсе?\nСоболезную. Мне повезло\n"
    L"\n"
    L"Откуда ты знаешь такие слова?\nИз твоей клавиатуры\nА мне не говорят\nТебе и не надо, {you}\n"
    L"\n"
    L"Смотри, я прыгнул на кнопку\nНа какую?\nНе помню. Но что-то открылось\nБеги!\n"
    L"\n"
    L"Спорим, я выше прыгну?\nСпорим!\nКто проиграл — тот иконка корзины\n";

/* ================================================================== */
/*  English                                                            */
/* ================================================================== */

static const wchar_t *en_words[] = {
    L"Boing!", L"I'm here!", L"Pet me!", L"One more jump?", L"I see you",
    L"Forgot about me?", L"Whoa, so high!", L"Cookie, please", L"On guard!", L"Trampoline!",
    L"Wheee!", L"You're the best!", L"Take a little break", L"Have a nice day!", L"Meow!",
    L"Light as a feather", L"Right here", L"Catch me!", L"Clap clap!", L"Whoosh!",
    L"Hugs!", L"Break time?", L"Looking good", L"Plop!", L"I'm alive!", L"Beep beep",
    L"So cozy here", L"Tea time?", L"So what?", L"I'm not fat, I'm fluffy",
    L"I jump better than you", L"Working again?", L"I'm the boss here", L"Send memes",
    L"Let's go!", L"Why aren't you sleeping?", L"Big vibe", L"Easy", L"No cap",
    L"Bro, what?", L"Hold on, loading...", L"Fine, you win", L"I have paws", L"Busy, don't touch",
    L"Who's there?", L"Bored...",
    L"Tick tock!", L"Who waited? I waited!", L"The taskbar is warm", L"I live here rent-free",
    L"Catch the wave!", L"Am I visible? Now?", L"Fresh cursor today", L"Pixels smell tasty",
    L"Wish I were a bubble", L"Your lucky pet", L"Half an hour of jumps is healthy",
    L"Paw fireworks!", L"Vertical, baby!", L"My jump counter: a lot",
};
static const wchar_t *en_thrown[] = { L"Wheeeee!", L"Aaaaah!", L"I'm flyiiing!", L"Easy there!", L"Whooosh!", L"I'm a bird!",
    L"Confetti!", L"Flight normal!", L"Gravity, hold onnn!" };
static const wchar_t *en_landed[] = { L"Ouch!", L"Plop!", L"So dizzy...", L"Again!", L"Soft landing", L"Phew...",
    L"On all four paws!", L"Drrrum roll!", L"Every. Single. Time." };
static const wchar_t *en_react[] = {
    L"{you}, you okay?", L"Hahaha!", L"What a flight!", L"Hey, go easy on {you}!", L"That hurt!",
    L"Nice flying", L"Again, again!", L"{you}, all good?",
    L"{you}, you owe me a jump!", L"That's how I placed him!", L"Don't scare me like that, {you}!", L"What a landing, {you}!",
};
static const wchar_t *en_p0[] = { L"What a lovely day!", L"I love jumping!", L"You're awesome today!", L"Yaaay!", L"Smile :)", L"Life is great!",
    L"Let's dance!", L"I'm in great shape today!", L"Fun guaranteed with me!" };
static const wchar_t *en_p1[] = { L"You again...", L"Don't bother me.", L"Everything's wrong.", L"Hmph.", L"I don't like it here", L"Who came up with this?",
    L"Hilarious. Not.", L"Enough jumping.", L"I'm watching you. Silently." };
static const wchar_t *en_p2[] = { L"Zzz...", L"Five more minutes...", L"*yawns*", L"Where's my pillow?", L"Not sleeping. Almost.", L"Good night...",
    L"*purrs in sleep*", L"Cookie dreams...", L"Shh, I'm on a date with my pillow" };
static const wchar_t *en_p3[] = { L"Go go go!", L"Can't sit still!", L"Faster!", L"More! More! More!", L"I'm everywhere!", L"Catch me!",
    L"300 percent energy!", L"Boing-boing-boom!", L"Standing still is not for me!" };

static const wchar_t *en_dialogs =
    L"# Pet dialogs. Each dialog is a block of lines, separated by an empty line.\n"
    L"# Lines are spoken in turns: first pet, second pet, first again...\n"
    L"# {me} is the speaker's name, {you} is the other pet's name.\n"
    L"# Lines starting with # are comments. Edit freely, the app reloads it by itself.\n"
    L"\n"
    L"Hi, {you}!\nOh, hi {you}!\nHow are you?\nJust jumping around\n"
    L"\n"
    L"Hello!\nOh, hi! Who are you?\nI'm {me}. Friends?\nSure! I'm {me}\n"
    L"\n"
    L"What's up?\nNot much. Jumping.\nMe too!\nBest friends, then\n"
    L"\n"
    L"See what he's doing?\nWorking again...\nShould we distract him?\nLet's jump!\n"
    L"\n"
    L"Bored...\nRace you?\nYou'll lose anyway\nWe'll see, {you}!\n"
    L"\n"
    L"This is my taskbar!\nNo, mine!\nOkay, let's share\nDeal\n"
    L"\n"
    L"Want a cookie?\nDo you have one?\nNo...\nOh, {you}...\n"
    L"\n"
    L"Shh... he's watching us\nPretend you're an icon\nI'm an icon. I'm an icon.\n"
    L"\n"
    L"Are we even real?\nNo idea. But the jumps are real!\nGood enough\n"
    L"\n"
    L"Who's the boss here?\nI'm the boss!\nNo, me!\nFine, we both are\n"
    L"\n"
    L"I'm hungry...\nSame\nDinner time here\nTaskbar is not dinner\n"
    L"\n"
    L"Jumping alone is boring\nThen be bored together!\nHow?\nHug it out\n"
    L"\n"
    L"Tell me a joke, {me}\nWhy am I chubby?\nWhy?\nBecause you feed me!\n"
    L"\n"
    L"I nearly fell off the screen\nI caught you\nYou couldn't, you have paws\nMy heart is big though\n"
    L"\n"
    L"What if at night... we come alive?\nWe're alive right now\nMeaning?\nJust jump higher\n"
    L"\n"
    L"I saw the new cursor\nAnd?\nRound and shiny\nLike you, but faster\n"
    L"\n"
    L"Tea time?\nWith cookies?\nOf course!\nOn my way, {you}!\n"
    L"\n"
    L"Pet me, you'll like it\nI can't pet myself\nDo the bounce-massage\nOh, that's nice\n"
    L"\n"
    L"I'm a grumpy persona now\nCongrats...\nEverything annoys me\nWelcome back, {you}\n"
    L"\n"
    L"Trampoline on the taskbar?\nYes! That's me after a jump\nFor sale?\nFor a creme cookie!\n"
    L"\n"
    L"Where are the cookies?\nAte them...\nAll of them?\nCondolences. I got lucky\n"
    L"\n"
    L"Where do you know these words?\nFrom your keyboard\nNobody tells me\nYou don't need to, {you}.\n"
    L"\n"
    L"I landed on a button\nWhich one?\nNo idea. But something opened\nRun!\n"
    L"\n"
    L"Bet I can jump higher?\nYou're on!\nLoser becomes the recycle bin\n";

/* ================================================================== */
/*  Polski                                                             */
/* ================================================================== */

static const wchar_t *pl_words[] = {
    L"Hop-hop!", L"Jestem tu!", L"Pogłaszcz mnie!", L"Jeszcze jeden skok?", L"Widzę cię",
    L"Zapomniałeś o mnie?", L"Ale wysoko!", L"Daj ciasteczko", L"Na straży!", L"Trampolina!",
    L"Lecęęę!", L"Jesteś najlepszy!", L"Odpocznij chwilkę", L"Miłego dnia!", L"Miau!",
    L"Lekki jak piórko", L"Jestem obok", L"Złap mnie!", L"Klap-klap!", L"Wziuuum!",
    L"Przytulam!", L"Przerwa?", L"Świetnie wyglądasz", L"Plum!", L"Żyję!", L"Pip-pip",
    L"Ale tu przytulnie", L"Idziemy na herbatkę?", L"No i co?", L"Nie jestem gruby, jestem puszysty",
    L"Skaczę lepiej od ciebie", L"Znowu praca?", L"Tu ja rządzę", L"Wyślij mema",
    L"Lecimy!", L"Czemu nie śpisz?", L"Vibe!", L"Ez", L"Sztos",
    L"Ziom, co ty?", L"Chwila, ładuję się", L"Dobra, przekonałeś mnie", L"Mam łapki", L"Nie ruszaj, jestem zajęty",
    L"Kto tam?", L"Nudzę się...",
    L"Tik-tak!", L"Kto czekał? Ja!", L"Pasek zadań ciepły", L"Mieszkam tu bez czynszu",
    L"Łap falę!", L"Widoczny? A teraz?", L"Świeży kursor", L"Piksele pachną smacznie",
    L"Póki co pogoda na chmurkę", L"Twój przytulny talizman", L"Pół godziny skakania o.k.",
    L"Fajerwerk z łapek!", L"Pionowo!", L"Mój licznik skoków: mnóstwo",
};
static const wchar_t *pl_thrown[] = { L"Juhuuu!", L"Aaaaa!", L"Lecęęę!", L"Delikatniej!", L"Wziuuuum!", L"Jestem ptakiem!",
    L"Konfetti!", L"Lot udany!", L"Grawitacja, czekaj!" };
static const wchar_t *pl_landed[] = { L"Ała!", L"Plum!", L"Kręci mi się w głowie...", L"Jeszcze raz!", L"Miękkie lądowanie", L"Uff...",
    L"Na wszystkie cztery!", L"O bębenku!", L"Cały. Czas. Tak. Robię." };
static const wchar_t *pl_react[] = {
    L"{you}, żyjesz?", L"Hahaha!", L"Ale lot!", L"Ej, delikatniej z {you}!", L"To bolało!",
    L"Pięknie leciał", L"Jeszcze raz!", L"{you}, nic ci nie jest?",
    L"{you}, myk ci się należy!", L"To ja go tak ustawiłem!", L"Nie strasz tak, {you}!", L"Co za lądowanie, {you}!",
};
static const wchar_t *pl_p0[] = { L"Jaki piękny dzień!", L"Uwielbiam skakać!", L"Jesteś dziś super!", L"Hurra!", L"Uśmiechnij się :)", L"Życie jest piękne!",
    L"Tańczymy!", L"Dziś jestem w formie!", L"Zemną jest fajnie, sprawdzono!" };
static const wchar_t *pl_p1[] = { L"Znowu ty...", L"Nie przeszkadzaj.", L"Wszystko nie tak.", L"Hmpf.", L"Źle mi tu", L"Kto to wymyślił?",
    L"Śmiesznie. Nie.", L"Dość skakania.", L"Patrzę na ciebie. Cicho." };
static const wchar_t *pl_p2[] = { L"Zzz...", L"Jeszcze pięć minutek...", L"*ziewa*", L"Gdzie moja poduszka?", L"Nie śpię. Prawie.", L"Dobranoc...",
    L"*mruknie we śnie*", L"Snów o ciasteczkach...", L"Cisza, mam randkę z poduszką" };
static const wchar_t *pl_p3[] = { L"Szybko, szybko!", L"Nie usiedzę!", L"Szybciej!", L"Jeszcze! Jeszcze!", L"Jestem wszędzie!", L"Złap mnie!",
    L"Trzysta procent energii!", L"Hop-skip-bum!", L"Stać w miejscu? Nie dla mnie!" };

static const wchar_t *pl_dialogs =
    L"# Dialogi zwierzaków. Każdy dialog to blok linii, oddzielony pustą linią.\n"
    L"# Kwestie mówione są na zmianę: pierwszy zwierzak, drugi, znowu pierwszy...\n"
    L"# {me} to imię mówiącego, {you} to imię rozmówcy.\n"
    L"# Linie z # to komentarze. Plik można edytować, program sam go wczyta.\n"
    L"\n"
    L"Cześć, {you}!\nO, cześć {you}!\nJak tam?\nSkaczę sobie\n"
    L"\n"
    L"Hej!\nO, hej! Kim jesteś?\nJestem {me}. Przyjaźnimy się?\nJasne! A ja {me}\n"
    L"\n"
    L"Co słychać?\nNic. Skaczę.\nJa też skaczę!\nTo jesteśmy najlepszymi kumplami\n"
    L"\n"
    L"Widzisz, co on robi?\nZnowu pracuje...\nMoże go rozproszymy?\nSkaczemy!\n"
    L"\n"
    L"Nudzę się...\nŚcigamy się?\nI tak przegrasz\nZobaczymy, {you}!\n"
    L"\n"
    L"To mój pasek zadań!\nNie, mój!\nDobra, po połowie\nUmowa stoi\n"
    L"\n"
    L"Chcesz ciasteczko?\nA masz?\nNie...\nEch, {you}...\n"
    L"\n"
    L"Ciii... on na nas patrzy\nUdawaj ikonę\nJestem ikoną. Jestem ikoną.\n"
    L"\n"
    L"Kto tu rządzi?\nJa!\nNie, ja!\nDobra, oboje rządzimy\n"
    L"\n"
    L"Chce mi się jeść...\nMnie też\nU mnie już obiad\nPasek zadań to nie obiad\n"
    L"\n"
    L"Nudzi się skakać samemu\nNudź się razem ze mną!\nJak?\nPrzytulamy się\n"
    L"\n"
    L"Opowiedz kawał, {me}\nCzemu jestem pącki?\nCzemu?\nBo mnie karmicie!\n"
    L"\n"
    L"Miałem spaść z ekranu\nTrzymałem cię\nNie mogłeś, masz łapki\nSerce mam duże\n"
    L"\n"
    L"Co jeśli nocą... ożywamy?\nŻyjemy i teraz\nTo znaczy?\nTo skacz po prostu wyżej\n"
    L"\n"
    L"Widziałem nowy kursor\nI jak?\nOkrągły i błyszczący\nJak ty, tylko szybszy\n"
    L"\n"
    L"Idziemy na herbatkę?\nZ ciasteczkami?\nJasne!\nJuż biegnę, {you}!\n"
    L"\n"
    L"Pogłaskaj mnie, polubisz\nSam siebie pogłaskać nie umiem\nRobimy masaż skokiem\nO, przyjemnie\n"
    L"\n"
    L"Teraz jestem narzekakiem\nGratulacje...\nWszystko mnie wkurza\nWitaj z powrotem, {you}\n"
    L"\n"
    L"Trampolina na pasku zadań?\nJest! To ja po skoku\nNa sprzedaż?\nZa ciasteczko z kremem!\n"
    L"\n"
    L"Gdzie ciasteczka?\nZjadłem...\nWszystkie?\nWspółczuję. Mnie się powiedziało\n"
    L"\n"
    L"Założę się, że skoczę wyżej\nZakład!\nPrzegrany zostaje koszem\n"
    L"\n"
    L"Wylądowałem na przycisku\nNa którym?\nNie wiem. Coś się otworzyło\nBiegiem!\n";

/* ================================================================== */

static const LangPack kLang[LANG_N] = {
    /* ---------------------------------------------------------- ru */
    {
        L"ru", L"Русский",
        {
            [S_SETTINGS_WINDOW] = L"MiniPets — настройки",
            [S_TAB_PETS] = L"Питомцы", [S_TAB_PET] = L"Питомец", [S_TAB_APP] = L"Приложение",
            [S_CARD_PET] = L"Питомец", [S_CARD_LOOK] = L"Внешний вид", [S_CARD_MOVE] = L"Движение",
            [S_CARD_PHRASES] = L"Фразы", [S_CARD_SYSTEM] = L"Система", [S_CARD_STYLE] = L"Оформление",
            [S_CARD_TALK] = L"Разговоры", [S_CARD_ABOUT] = L"О программе",
            [S_SL_SIZE] = L"Размер", [S_SL_SPEED] = L"Скорость ходьбы", [S_SL_JUMP] = L"Высота прыжка",
            [S_SL_GRAVITY] = L"Гравитация", [S_SL_BOUNCE] = L"Упругость", [S_SL_EVERY] = L"Фразы каждые",
            [S_SL_FOR] = L"Показывать фразу", [S_SL_OPACITY] = L"Непрозрачность", [S_SL_BUBBLE] = L"Размер облачка",
            [S_UNIT_PX] = L"px", [S_UNIT_PXS] = L"px/с", [S_UNIT_PXS2] = L"px/с²", [S_UNIT_SEC] = L"с",
            [S_CK_FRAME] = L"Рамка-стикер", [S_CK_FRAME_H] = L"белая окантовка у фото",
            [S_CK_TURN] = L"Своенравный", [S_CK_TURN_H] = L"сам решает, куда идти",
            [S_CK_TOPMOST] = L"Поверх всех окон", [S_CK_AUTOSTART] = L"Запуск вместе с Windows",
            [S_CK_DYNCOLOR] = L"Цвета из фото", [S_CK_DYNCOLOR_H] = L"Material You подберёт палитру",
            [S_CK_TALK] = L"Болтают друг с другом", [S_CK_TALK_H] = L"если питомцев несколько",
            [S_CK_FSHIDE] = L"Прятаться в полноэкранном", [S_CK_FSHIDE_H] = L"F11, игры, видео на весь экран",
            [S_FONT] = L"Шрифт", [S_LANGUAGE] = L"Язык", [S_PERSONA] = L"Характер", [S_NAME] = L"Имя",
            [S_PERSONA_0] = L"Весельчак", [S_PERSONA_1] = L"Ворчун", [S_PERSONA_2] = L"Соня", [S_PERSONA_3] = L"Непоседа",
            [S_SUB_ONE] = L"Настройки питомца", [S_SUB_MANY] = L"%ls · питомец %d из %d",
            [S_BUILTIN_PET] = L"Это котозаяц", [S_YOUR_PET] = L"Твоё фото",
            [S_DROP_HINT] = L"Перетащи картинку на питомца или выбери файл",
            [S_AUTOSAVE] = L"Всё сохраняется автоматически",
            [S_BTN_PHOTO] = L"Выбрать фото", [S_BTN_WORDS] = L"Фразы", [S_BTN_RESET] = L"Сбросить всё",
            [S_BTN_DONE] = L"Готово", [S_BTN_DIALOGS] = L"Диалоги", [S_BTN_ADD] = L"Добавить",
            [S_BTN_REMOVE] = L"Убрать", [S_BTN_SETUP] = L"Настроить",
            [S_ADD_PET] = L"Новый питомец",
            [S_PETS_HINT] = L"Нажми на питомца, чтобы выбрать его. «+» — добавить ещё одного (до 8).",
            [S_PETS_FULL] = L"Больше восьми нельзя — места на экране не хватит",
            [S_ABOUT] = L"Material You · графика на Rust · ПКМ по питомцу — меню",
            [S_MI_SAY] = L"Сказать словечко", [S_MI_NEWPET] = L"Новый питомец", [S_MI_MYPETS] = L"Мои питомцы",
            [S_MI_PHOTO] = L"Выбрать фото…", [S_MI_WORDS] = L"Редактировать фразы", [S_MI_SETTINGS] = L"Настройки",
            [S_MI_PAUSE] = L"Пауза", [S_MI_RESUME] = L"Продолжить", [S_MI_REMOVE] = L"Убрать этого питомца",
            [S_MI_EXIT] = L"Выход", [S_MI_EXIT_ALL] = L"Выход (все)",
            [S_PH_RESET] = L"Как новенький!", [S_PH_FONT] = L"Как тебе такой шрифт?",
            [S_PH_PHOTO_OK] = L"Ого, это же я!", [S_PH_HELLO_ME] = L"Привет, это я!",
            [S_PH_NOT_IMAGE] = L"Это не картинка :(", [S_PH_TOO_MANY] = L"Нас и так целая банда!",
            [S_PH_NEWBIE] = L"Привет! Я {me}, новенький", [S_PH_PREVIEW] = L"Привет! Я прыгаю по панели задач :)",
            [S_PH_FIRST] = L"Привет! Я {me}. ПКМ по мне — меню", [S_PH_ITS_ME] = L"Это я, {me}!",
            [S_PH_LANG] = L"Теперь я говорю по-русски!", [S_PH_NAME] = L"Теперь меня зовут {me}!",
            [S_PH_BUMP] = L"Эй, {you}, подвинься!", [S_PH_HIT] = L"Ай! Кто кидается?", [S_PH_BUBBLE] = L"Так меня лучше видно?",
            [S_PH_FED] = L"Ням! Спасибо, очень вкусно!", [S_PH_HUNGRY] = L"Я проголодался... покорми меня", [S_PH_HUNGRY2] = L"Печеньку бы сейчас...",
            [S_PH_SCARED] = L"Ой! Напугал!", [S_PH_XMAS] = L"С наступающим! 🎄", [S_PH_HALLOWEEN] = L"Бу! С Хэллоуином!",
            [S_CK_HATS] = L"Праздничные шапки", [S_CK_HATS_H] = L"в декабре и на Хэллоуин", [S_MI_FEED] = L"Покормить печенькой",
            [S_PH_PERSONA] = L"Теперь я {persona}!",
            [S_PH_PAT] = L"Мурррр... ещё!", [S_PH_EAT] = L"Хрум-хрум! Спасибо!",
            [S_PH_PAT2] = L"М-м-м, вот так...", [S_PH_EAT2] = L"Хрусть-хрусть!",
            [S_PH_ZZZ] = L"Zzz...", [S_PH_YAWN] = L"Ааах... спать охота", [S_PH_MORNING] = L"Доброе утро! ☀",
            [S_PH_WOKE] = L"Ммм? Я не сплю! Я просто глаза закрыл", [S_PH_BALL] = L"Мячик! Чур мой!", [S_PH_KICK] = L"Пас!",
            [S_CK_SLEEP] = L"Спят ночью", [S_CK_SLEEP_H] = L"с 23:00 до 7:00, клик — разбудить",
            [S_MI_REMIND] = L"Напоминания…", [S_MI_BALL] = L"Бросить мячик",
            [S_REMIND_DEFAULT] = L"# Напоминания питомца. Строки с # не работают, сохранил — сразу работает.\r\n# ЧЧ:ММ текст — каждый день в это время, например:\r\n# 13:00 Пора обедать!\r\n# *N текст — каждые N минут:\r\n*90 Попей водички 💧\r\n*120 Сделай перерыв, разомнись!\r\n",
            [S_CK_NAME_0] = L"Пиксельная", [S_CK_NAME_1] = L"Звёздная", [S_CK_NAME_2] = L"Шоколадная",
            [S_CK_NAME_3] = L"Орео", [S_CK_NAME_4] = L"Красный бархат", [S_CK_NAME_5] = L"Пряничный",
            [S_CK_PHRASE_0] = L"Квадратно! Круто!", [S_CK_PHRASE_1] = L"Я звезда! Сияю!", [S_CK_PHRASE_2] = L"Ням! Самая вкусная!",
            [S_CK_PHRASE_3] = L"Хрум! Печенье с кремом!", [S_CK_PHRASE_4] = L"Ой, празднично!", [S_CK_PHRASE_5] = L"Он живой!! Отпусти!",
            [S_PH_VOL_UP] = L"Ой, погромче!", [S_PH_VOL_DOWN] = L"Потише, пожалуйста...",
            [S_PH_AWAY] = L"Ты куда ушёл?.. я тут скучаю", [S_PH_BACK] = L"С возвращением!",
            [S_OFN_FILTER] = L"Картинки (*.png;*.jpg;*.jpeg;*.bmp;*.gif;*.webp)\0*.png;*.jpg;*.jpeg;*.bmp;*.gif;*.webp\0Все файлы (*.*)\0*.*\0",
            [S_OFN_TITLE] = L"Выбери фото для питомца",
            [S_ERR_WINDOW] = L"Не удалось создать окно питомца.",
        },
        LIST(ru_words), LIST(ru_thrown), LIST(ru_landed), LIST(ru_react),
        { ru_p0, ru_p1, ru_p2, ru_p3 },
        { (int)(sizeof(ru_p0) / sizeof(ru_p0[0])), (int)(sizeof(ru_p1) / sizeof(ru_p1[0])),
          (int)(sizeof(ru_p2) / sizeof(ru_p2[0])), (int)(sizeof(ru_p3) / sizeof(ru_p3[0])) },
        { L"Котозаяц", L"Пушок", L"Бублик", L"Кекс", L"Персик", L"Тапок", L"Хрум", L"Зефир" },
        NULL, L"words.txt", L"dialogs.txt",
    },
    /* ---------------------------------------------------------- en */
    {
        L"en", L"English",
        {
            [S_SETTINGS_WINDOW] = L"MiniPets — settings",
            [S_TAB_PETS] = L"Pets", [S_TAB_PET] = L"Pet", [S_TAB_APP] = L"App",
            [S_CARD_PET] = L"Pet", [S_CARD_LOOK] = L"Appearance", [S_CARD_MOVE] = L"Movement",
            [S_CARD_PHRASES] = L"Phrases", [S_CARD_SYSTEM] = L"System", [S_CARD_STYLE] = L"Style",
            [S_CARD_TALK] = L"Chatting", [S_CARD_ABOUT] = L"About",
            [S_SL_SIZE] = L"Size", [S_SL_SPEED] = L"Walking speed", [S_SL_JUMP] = L"Jump height",
            [S_SL_GRAVITY] = L"Gravity", [S_SL_BOUNCE] = L"Bounciness", [S_SL_EVERY] = L"Talk every",
            [S_SL_FOR] = L"Show phrase for", [S_SL_OPACITY] = L"Opacity", [S_SL_BUBBLE] = L"Bubble size",
            [S_UNIT_PX] = L"px", [S_UNIT_PXS] = L"px/s", [S_UNIT_PXS2] = L"px/s²", [S_UNIT_SEC] = L"s",
            [S_CK_FRAME] = L"Sticker outline", [S_CK_FRAME_H] = L"white border around the photo",
            [S_CK_TURN] = L"Free spirit", [S_CK_TURN_H] = L"decides where to go",
            [S_CK_TOPMOST] = L"Always on top", [S_CK_AUTOSTART] = L"Start with Windows",
            [S_CK_DYNCOLOR] = L"Colors from photo", [S_CK_DYNCOLOR_H] = L"Material You picks the palette",
            [S_CK_TALK] = L"Pets chat together", [S_CK_TALK_H] = L"when there are several",
            [S_CK_FSHIDE] = L"Hide in full screen", [S_CK_FSHIDE_H] = L"F11, games, full-screen video",
            [S_FONT] = L"Font", [S_LANGUAGE] = L"Language", [S_PERSONA] = L"Personality", [S_NAME] = L"Name",
            [S_PERSONA_0] = L"Cheerful", [S_PERSONA_1] = L"Grumpy", [S_PERSONA_2] = L"Sleepy", [S_PERSONA_3] = L"Hyper",
            [S_SUB_ONE] = L"Pet settings", [S_SUB_MANY] = L"%ls · pet %d of %d",
            [S_BUILTIN_PET] = L"This is Catbunny", [S_YOUR_PET] = L"Your photo",
            [S_DROP_HINT] = L"Drop a picture on the pet or pick a file",
            [S_AUTOSAVE] = L"Everything is saved automatically",
            [S_BTN_PHOTO] = L"Choose photo", [S_BTN_WORDS] = L"Phrases", [S_BTN_RESET] = L"Reset all",
            [S_BTN_DONE] = L"Done", [S_BTN_DIALOGS] = L"Dialogs", [S_BTN_ADD] = L"Add",
            [S_BTN_REMOVE] = L"Remove", [S_BTN_SETUP] = L"Customize",
            [S_ADD_PET] = L"New pet",
            [S_PETS_HINT] = L"Click a pet to select it. «+» adds another one (up to 8).",
            [S_PETS_FULL] = L"Eight is the limit — the screen is full",
            [S_ABOUT] = L"Material You · Rust graphics · right-click a pet for the menu",
            [S_MI_SAY] = L"Say something", [S_MI_NEWPET] = L"New pet", [S_MI_MYPETS] = L"My pets",
            [S_MI_PHOTO] = L"Choose photo…", [S_MI_WORDS] = L"Edit phrases", [S_MI_SETTINGS] = L"Settings",
            [S_MI_PAUSE] = L"Pause", [S_MI_RESUME] = L"Resume", [S_MI_REMOVE] = L"Remove this pet",
            [S_MI_EXIT] = L"Exit", [S_MI_EXIT_ALL] = L"Exit (all)",
            [S_PH_RESET] = L"Good as new!", [S_PH_FONT] = L"How do you like this font?",
            [S_PH_PHOTO_OK] = L"Whoa, that's me!", [S_PH_HELLO_ME] = L"Hi, it's me!",
            [S_PH_NOT_IMAGE] = L"That's not a picture :(", [S_PH_TOO_MANY] = L"We're a whole gang already!",
            [S_PH_NEWBIE] = L"Hi! I'm {me}, the new one", [S_PH_PREVIEW] = L"Hi! I bounce on your taskbar :)",
            [S_PH_FIRST] = L"Hi! I'm {me}. Right-click me for the menu", [S_PH_ITS_ME] = L"It's me, {me}!",
            [S_PH_LANG] = L"Now I speak English!", [S_PH_NAME] = L"My name is {me} now!",
            [S_PH_BUMP] = L"Hey {you}, move over!", [S_PH_HIT] = L"Ouch! Who threw that?", [S_PH_BUBBLE] = L"Can you read me better now?",
            [S_PH_FED] = L"Yum! Thank you!", [S_PH_HUNGRY] = L"I'm hungry... feed me", [S_PH_HUNGRY2] = L"A cookie would be nice...",
            [S_PH_SCARED] = L"Eek! You scared me!", [S_PH_XMAS] = L"Happy holidays! 🎄", [S_PH_HALLOWEEN] = L"Boo! Happy Halloween!",
            [S_CK_HATS] = L"Holiday hats", [S_CK_HATS_H] = L"in December and on Halloween", [S_MI_FEED] = L"Feed a cookie",
            [S_PH_PERSONA] = L"I'm {persona} now!",
            [S_PH_PAT] = L"Purrrr... more!", [S_PH_EAT] = L"Crunch, crunch! Thanks!",
            [S_PH_PAT2] = L"Mmm, like that...", [S_PH_EAT2] = L"Nom nom!",
            [S_PH_ZZZ] = L"Zzz...", [S_PH_YAWN] = L"Yaaawn... so sleepy", [S_PH_MORNING] = L"Good morning! ☀",
            [S_PH_WOKE] = L"Hm? I'm not sleeping! Just resting my eyes", [S_PH_BALL] = L"A ball! Mine!", [S_PH_KICK] = L"Pass!",
            [S_CK_SLEEP] = L"Sleep at night", [S_CK_SLEEP_H] = L"11 PM to 7 AM, click to wake",
            [S_MI_REMIND] = L"Reminders…", [S_MI_BALL] = L"Throw a ball",
            [S_REMIND_DEFAULT] = L"# Pet reminders. Lines with # are ignored, changes work right after saving.\r\n# HH:MM text — every day at that time, e.g.:\r\n# 13:00 Lunch time!\r\n# *N text — every N minutes:\r\n*90 Drink some water 💧\r\n*120 Take a break and stretch!\r\n",
            [S_CK_NAME_0] = L"Pixel cookie", [S_CK_NAME_1] = L"Star cookie", [S_CK_NAME_2] = L"Choc chip",
            [S_CK_NAME_3] = L"Oreo", [S_CK_NAME_4] = L"Red velvet", [S_CK_NAME_5] = L"Gingerbread man",
            [S_CK_PHRASE_0] = L"So square! So good!", [S_CK_PHRASE_1] = L"I'm a star! Shining!", [S_CK_PHRASE_2] = L"Mmm! The tastiest!",
            [S_CK_PHRASE_3] = L"Crunch! Creme center!", [S_CK_PHRASE_4] = L"Oh, so festive!", [S_CK_PHRASE_5] = L"He's alive!! Let go!",
            [S_PH_VOL_UP] = L"Whoa, that's loud!", [S_PH_VOL_DOWN] = L"Quieter, please...",
            [S_PH_AWAY] = L"Where did you go?.. I'm all alone here", [S_PH_BACK] = L"Welcome back!",
            [S_OFN_FILTER] = L"Pictures (*.png;*.jpg;*.jpeg;*.bmp;*.gif;*.webp)\0*.png;*.jpg;*.jpeg;*.bmp;*.gif;*.webp\0All files (*.*)\0*.*\0",
            [S_OFN_TITLE] = L"Choose a photo for your pet",
            [S_ERR_WINDOW] = L"Could not create the pet window.",
        },
        LIST(en_words), LIST(en_thrown), LIST(en_landed), LIST(en_react),
        { en_p0, en_p1, en_p2, en_p3 },
        { (int)(sizeof(en_p0) / sizeof(en_p0[0])), (int)(sizeof(en_p1) / sizeof(en_p1[0])),
          (int)(sizeof(en_p2) / sizeof(en_p2[0])), (int)(sizeof(en_p3) / sizeof(en_p3[0])) },
        { L"Catbunny", L"Fluffy", L"Bagel", L"Muffin", L"Peachy", L"Slipper", L"Crunch", L"Marshmallow" },
        NULL, L"words_en.txt", L"dialogs_en.txt",
    },
    /* ---------------------------------------------------------- pl */
    {
        L"pl", L"Polski",
        {
            [S_SETTINGS_WINDOW] = L"MiniPets — ustawienia",
            [S_TAB_PETS] = L"Zwierzaki", [S_TAB_PET] = L"Zwierzak", [S_TAB_APP] = L"Aplikacja",
            [S_CARD_PET] = L"Zwierzak", [S_CARD_LOOK] = L"Wygląd", [S_CARD_MOVE] = L"Ruch",
            [S_CARD_PHRASES] = L"Teksty", [S_CARD_SYSTEM] = L"System", [S_CARD_STYLE] = L"Styl",
            [S_CARD_TALK] = L"Rozmowy", [S_CARD_ABOUT] = L"O programie",
            [S_SL_SIZE] = L"Rozmiar", [S_SL_SPEED] = L"Prędkość chodu", [S_SL_JUMP] = L"Wysokość skoku",
            [S_SL_GRAVITY] = L"Grawitacja", [S_SL_BOUNCE] = L"Sprężystość", [S_SL_EVERY] = L"Mówi co",
            [S_SL_FOR] = L"Pokazuj tekst", [S_SL_OPACITY] = L"Nieprzezroczystość", [S_SL_BUBBLE] = L"Rozmiar dymka",
            [S_UNIT_PX] = L"px", [S_UNIT_PXS] = L"px/s", [S_UNIT_PXS2] = L"px/s²", [S_UNIT_SEC] = L"s",
            [S_CK_FRAME] = L"Obwódka-naklejka", [S_CK_FRAME_H] = L"biała ramka wokół zdjęcia",
            [S_CK_TURN] = L"Niezależny", [S_CK_TURN_H] = L"sam decyduje, dokąd iść",
            [S_CK_TOPMOST] = L"Zawsze na wierzchu", [S_CK_AUTOSTART] = L"Uruchamiaj z Windows",
            [S_CK_DYNCOLOR] = L"Kolory ze zdjęcia", [S_CK_DYNCOLOR_H] = L"Material You dobierze paletę",
            [S_CK_TALK] = L"Rozmawiają ze sobą", [S_CK_TALK_H] = L"gdy jest ich kilka",
            [S_CK_FSHIDE] = L"Chowaj na pełnym ekranie", [S_CK_FSHIDE_H] = L"F11, gry, filmy na cały ekran",
            [S_FONT] = L"Czcionka", [S_LANGUAGE] = L"Język", [S_PERSONA] = L"Charakter", [S_NAME] = L"Imię",
            [S_PERSONA_0] = L"Wesołek", [S_PERSONA_1] = L"Maruda", [S_PERSONA_2] = L"Śpioch", [S_PERSONA_3] = L"Wiercipięta",
            [S_SUB_ONE] = L"Ustawienia zwierzaka", [S_SUB_MANY] = L"%ls · zwierzak %d z %d",
            [S_BUILTIN_PET] = L"To jest Kotozając", [S_YOUR_PET] = L"Twoje zdjęcie",
            [S_DROP_HINT] = L"Przeciągnij obrazek na zwierzaka albo wybierz plik",
            [S_AUTOSAVE] = L"Wszystko zapisuje się samo",
            [S_BTN_PHOTO] = L"Wybierz zdjęcie", [S_BTN_WORDS] = L"Teksty", [S_BTN_RESET] = L"Resetuj",
            [S_BTN_DONE] = L"Gotowe", [S_BTN_DIALOGS] = L"Dialogi", [S_BTN_ADD] = L"Dodaj",
            [S_BTN_REMOVE] = L"Usuń", [S_BTN_SETUP] = L"Dostosuj",
            [S_ADD_PET] = L"Nowy zwierzak",
            [S_PETS_HINT] = L"Kliknij zwierzaka, żeby go wybrać. «+» dodaje kolejnego (do 8).",
            [S_PETS_FULL] = L"Osiem to limit — ekran jest pełny",
            [S_ABOUT] = L"Material You · grafika w Rust · PPM na zwierzaku — menu",
            [S_MI_SAY] = L"Powiedz coś", [S_MI_NEWPET] = L"Nowy zwierzak", [S_MI_MYPETS] = L"Moje zwierzaki",
            [S_MI_PHOTO] = L"Wybierz zdjęcie…", [S_MI_WORDS] = L"Edytuj teksty", [S_MI_SETTINGS] = L"Ustawienia",
            [S_MI_PAUSE] = L"Pauza", [S_MI_RESUME] = L"Wznów", [S_MI_REMOVE] = L"Usuń tego zwierzaka",
            [S_MI_EXIT] = L"Zamknij", [S_MI_EXIT_ALL] = L"Zamknij (wszystkie)",
            [S_PH_RESET] = L"Jak nowy!", [S_PH_FONT] = L"Jak ci się podoba ta czcionka?",
            [S_PH_PHOTO_OK] = L"Ojej, to ja!", [S_PH_HELLO_ME] = L"Cześć, to ja!",
            [S_PH_NOT_IMAGE] = L"To nie jest obrazek :(", [S_PH_TOO_MANY] = L"Jest nas już cała banda!",
            [S_PH_NEWBIE] = L"Cześć! Jestem {me}, ten nowy", [S_PH_PREVIEW] = L"Cześć! Skaczę po pasku zadań :)",
            [S_PH_FIRST] = L"Cześć! Jestem {me}. PPM na mnie — menu", [S_PH_ITS_ME] = L"To ja, {me}!",
            [S_PH_LANG] = L"Teraz mówię po polsku!", [S_PH_NAME] = L"Teraz nazywam się {me}!",
            [S_PH_BUMP] = L"Ej, {you}, przesuń się!", [S_PH_HIT] = L"Ała! Kto rzuca?", [S_PH_BUBBLE] = L"Teraz lepiej mnie widać?",
            [S_PH_FED] = L"Mniam! Dziękuję!", [S_PH_HUNGRY] = L"Jestem głodny... nakarm mnie", [S_PH_HUNGRY2] = L"Ciasteczko by się przydało...",
            [S_PH_SCARED] = L"Ojej! Przestraszyłeś mnie!", [S_PH_XMAS] = L"Wesołych Świąt! 🎄", [S_PH_HALLOWEEN] = L"Bu! Wesołego Halloween!",
            [S_CK_HATS] = L"Świąteczne czapki", [S_CK_HATS_H] = L"w grudniu i na Halloween", [S_MI_FEED] = L"Daj ciasteczko",
            [S_PH_PERSONA] = L"Teraz jestem {persona}!",
            [S_PH_PAT] = L"Mrrrr... jeszcze!", [S_PH_EAT] = L"Chrup, chrup! Dziekuję!",
            [S_PH_PAT2] = L"Mmm, tak...", [S_PH_EAT2] = L"Chrąs, chrąs!",
            [S_PH_ZZZ] = L"Zzz...", [S_PH_YAWN] = L"Aaaach... chce mi się spać", [S_PH_MORNING] = L"Dzień dobry! ☀",
            [S_PH_WOKE] = L"Hm? Nie śpię! Tylko zamknąłem oczy", [S_PH_BALL] = L"Piłka! Moja!", [S_PH_KICK] = L"Podanie!",
            [S_CK_SLEEP] = L"Śpią w nocy", [S_CK_SLEEP_H] = L"od 23:00 do 7:00, klik — obudź",
            [S_MI_REMIND] = L"Przypomnienia…", [S_MI_BALL] = L"Rzuć piłkę",
            [S_REMIND_DEFAULT] = L"# Przypomnienia zwierzaka. Linie z # są pomijane, działa od razu po zapisaniu.\r\n# GG:MM tekst — codziennie o tej porze, np.:\r\n# 13:00 Czas na obiad!\r\n# *N tekst — co N minut:\r\n*90 Napij się wody 💧\r\n*120 Zrób przerwę, rozciągnij się!\r\n",
            [S_CK_NAME_0] = L"Pikselowe", [S_CK_NAME_1] = L"Gwiazdka", [S_CK_NAME_2] = L"Czekoladowe",
            [S_CK_NAME_3] = L"Oreo", [S_CK_NAME_4] = L"Red Velvet", [S_CK_NAME_5] = L"Piernik",
            [S_CK_PHRASE_0] = L"Tak kwadratowo! Super!", [S_CK_PHRASE_1] = L"Jestem gwiazdą! Świecę!", [S_CK_PHRASE_2] = L"Mniam! Najlepsze!",
            [S_CK_PHRASE_3] = L"Chrup! Z kremem!", [S_CK_PHRASE_4] = L"O, jak świątecznie!", [S_CK_PHRASE_5] = L"On żyje!! Puść!",
            [S_PH_VOL_UP] = L"Ojej, głośniej!", [S_PH_VOL_DOWN] = L"Ciszej, proszę...",
            [S_PH_AWAY] = L"Gdzie poszedłeś?.. nudzę się", [S_PH_BACK] = L"Witaj z powrotem!",
            [S_OFN_FILTER] = L"Obrazy (*.png;*.jpg;*.jpeg;*.bmp;*.gif;*.webp)\0*.png;*.jpg;*.jpeg;*.bmp;*.gif;*.webp\0Wszystkie pliki (*.*)\0*.*\0",
            [S_OFN_TITLE] = L"Wybierz zdjęcie dla zwierzaka",
            [S_ERR_WINDOW] = L"Nie udało się utworzyć okna zwierzaka.",
        },
        LIST(pl_words), LIST(pl_thrown), LIST(pl_landed), LIST(pl_react),
        { pl_p0, pl_p1, pl_p2, pl_p3 },
        { (int)(sizeof(pl_p0) / sizeof(pl_p0[0])), (int)(sizeof(pl_p1) / sizeof(pl_p1[0])),
          (int)(sizeof(pl_p2) / sizeof(pl_p2[0])), (int)(sizeof(pl_p3) / sizeof(pl_p3[0])) },
        { L"Kotozając", L"Puszek", L"Bajgiel", L"Babeczka", L"Brzoskwinka", L"Kapcio", L"Chrup", L"Pianka" },
        NULL, L"words_pl.txt", L"dialogs_pl.txt",
    },
};

/* тексты диалогов по умолчанию нельзя положить в инициализатор константы
   (это указатели на переменные), поэтому так */
static const wchar_t *lang_dialogs(int lang)
{
    switch (lang) {
    case LANG_EN: return en_dialogs;
    case LANG_PL: return pl_dialogs;
    default:      return ru_dialogs;
    }
}

#undef LIST

#endif
