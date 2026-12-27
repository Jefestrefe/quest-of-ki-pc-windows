#pragma once
#include "localization.hpp"
namespace ki {
// Original English adaptation of the local Japanese/Spanish reference text.
// Same page/floor keys, presentation timings and mapped screen bands as Spanish.
inline const LocalText* englishMessage(TextScene scene,int index){
 static const LocalText attract[]={
 {4,19,28,1,{L"By the Euphrates River",L"stood Babilim, city of",L"King Marduk. Its people",L"honored their gods and",L"worked and lived in peace."}},
 {4,19,28,1,{L"The god Anu gave them",L"the Blue Crystal Rod",L"and raised it above Babilim.",L"Its light promised eternal",L"abundance and prosperity."}},
 {4,19,28,1,{L"Hearing of this, Emperor",L"Balarant of the empire",L"of Sumar invaded Babilim.",L"He captured its people",L"and made them slaves."}},
 {4,19,28,1,{L"To seize the Crystal Rod,",L"Balarant ordered a tower",L"built all the way to heaven.",L"The blue light was hidden,",L"and the world fell into",L"darkness and fear."}},
 {4,19,28,1,{L"Enraged by this sacrilege,",L"Anu hurled a lightning bolt,",L"destroyed the tower, and",L"sealed the souls of the",L"imperial troops in the Rod."}},
 {4,19,28,1,{L"But in that darkened world,",L"Druaga, once defeated by",L"Ishtar, rose again. The",L"light of the Crystal Rod",L"had kept his power sealed."}},
 {4,19,28,1,{L"On waking, Druaga rebuilt",L"the tower with magic, stole",L"the Rod from heaven, and",L"hid it on the highest floor."}},
 {4,19,28,1,{L"Seeing this, Ishtar spoke",L"to Ki, the king's priestess:",L"Ki, to save the world,",L"someone must recover",L"the Rod from the tower."}},
 {4,19,28,1,{L"I will give you a magic",L"tiara. Your courage will",L"make your body lighter. Help",L"will come to those who are",L"pure of heart. Go, Ki!"}},
 {4,19,28,1,{L"So Ki set off for Druaga's",L"dangerous tower.",L"And now begins...",L"The Quest of Ki!"}}
 };
 static const LocalText dialogue[]={
 {4,19,28,1,{L"Ki thus reached the tower's",L"highest floor, only to",L"succumb to Druaga's magic.",L"Alas, she was turned",L"to stone."}},
 {4,19,28,1,{L"The Blue Crystal Rod split",L"into a red and a green rod.",L"Its power faded, and the",L"imperial knights once",L"sealed away came to life."}},
 {4,19,28,1,{L"Quox the dragon, spirit of",L"the Rod, split in two: the",L"Silver and Black Dragons.",L"Druaga stripped him",L"of his righteous heart."}},
 {4,19,28,1,{L"The story continues in",L"The Tower of Druaga, where",L"Gil, beloved of Ki, defeats",L"Druaga and rescues her..."}},
 {4,19,28,1,{L"You can still enjoy the",L"special stages.",L"Thank you very much!"}}
 };
 struct FloorText{int floor;LocalText text;};
 static const FloorText interlude[]={
 {1,{5,6,15,1,{L"Come on, Ki!",L"Your quest",L"begins. Take",L"the key, pass",L"through the",L"door and climb",L"to the next",L"floor."}}},
 {2,{5,6,15,1,{L"Press A to",L"jump! Keep an",L"eye on the",L"time remaining",L"in the upper",L"right corner."}}},
 {3,{5,6,15,1,{L"Hold A down to",L"jump higher.",L"Do your best,",L"but don't",L"overdo it."}}},
 {4,{5,6,15,1,{L"Press B to run",L"faster. Don't",L"rush so much",L"that you crash."}}},
 {7,{5,6,15,1,{L"Get the Wing",L"and you can",L"jump even",L"in midair."}}},
 {11,{5,6,15,1,{L"Time your",L"passage past",L"the salamander",L"fire carefully."}}},
 {13,{5,6,15,1,{L"The Barrier",L"will protect",L"you just once."}}},
 {14,{5,6,15,1,{L"Touch the",L"spiked floor",L"and you will",L"lose a life."}}},
 {16,{5,6,15,1,{L"Watch out for",L"invisible",L"enemies, too."}}},
 {23,{5,6,15,1,{L"There is",L"something that",L"vampires hate."}}},
 {33,{5,6,15,1,{L"The Barrier",L"won't protect",L"you against",L"will-o'-wisps."}}},
 {41,{5,6,15,1,{L"The basilisk's",L"eyes shine with",L"an evil light.",L"Don't look!"}}},
 {48,{5,6,15,1,{L"Watch not only",L"your feet, but",L"also your head."}}},
 {59,{5,6,15,1,{L"Well done!",L"Once you clear",L"this floor,",L"you'll finally",L"reach the top."}}},
 {61,{5,6,15,1,{L"The special",L"stages begin!",L"I have no more",L"advice to give.",L"Concentrate",L"and try to",L"clear them all",L"without dying."}}},
 {66,{5,6,15,1,{L"Sometimes",L"playing this",L"helps a barrel",L"maker. That's",L"what we call",L"cause and",L"effect."}}},
 {70,{5,6,15,1,{L"Ki! Turn",L"around.",L"On second look,",L"you really look",L"like the corner",L"stone in Genpei",L"Toma Den!"}}},
 {74,{5,6,15,1,{L"For a date,",L"nothing beats",L"Italian Tomato.",L"I recommend",L"the 400-yen",L"cheesecake,",L"served cold.",L"Risotto is",L"great, too!"}}},
 {79,{5,6,15,1,{L"Thanks to you,",L"the world is",L"at peace again.",L"You are no",L"longer my maid.",L"From now on,",L"protect the",L"world as the",L"goddess of war.",L"",L"Just kidding!",L"Just kidding!"}}},
 {83,{5,6,15,1,{L"With this much",L"snow, just stay",L"at home and",L"sleep in peace!",L"",L"My lord, the",L"heavy snowfall",L"prevents us",L"from going out",L"to battle."}}},
 {88,{5,6,15,1,{L"A hard road",L"still lies",L"ahead. When it",L"gets tough,",L"think of me",L"and keep going.",L"Take a treasure",L"chest to",L"remember me by!",L"See you!"}}},
 {92,{5,6,15,1,{L"Oh, brave Ki!",L"To die like",L"that! What a",L"country girl!",L"",L"Sorry, I was",L"only joking."}}},
 {96,{5,6,15,1,{L"Naa-hoo, The",L"World! I wanted",L"to say it, too."}}},
 {100,{5,6,15,1,{L"The special",L"stages we have",L"enjoyed so much",L"are ending. Now",L"it's time to",L"say goodbye.",L"Your host was",L"Ishtar, the",L"goddess of",L"love. All the",L"best!"}}}
 };
 static const FloorText warp[]={
 {1,{14,7,18,1,{L"Hello! You must",L"be Ki, right? I'm",L"Quox, a dragon",L"who lives in this",L"tower. Ishtar told",L"me about you.",L"I'll let you use",L"my secret passage.",L"Good luck!"}}},
 {6,{14,7,18,1,{L"With the Wing,",L"press and release",L"the button to",L"float in midair.",L"Good luck!"}}},
 {11,{14,7,18,1,{L"If a gap in the",L"floor is small,",L"you can run",L"across it.",L"Good luck!"}}},
 {19,{14,7,18,1,{L"Get Silence and",L"no more spells",L"or flames will",L"be cast.",L"Good luck!"}}},
 {28,{14,7,18,1,{L"Some treasures",L"shouldn't be",L"taken, and others",L"you don't need.",L"Good luck!"}}},
 {37,{14,7,18,1,{L"The basilisk",L"statue holds the",L"curse of the",L"basilisk defeated",L"by the hero Enki.",L"Be careful.",L"Good luck!"}}},
 {44,{14,7,18,1,{L"Some places can",L"only be crossed",L"by deliberately",L"hitting your head",L"and crouching.",L"Time it well.",L"Good luck!"}}},
 {51,{14,7,18,1,{L"If you obtain the",L"Blue Crystal Rod,",L"you can use magic.",L"By the way, Inari",L"is said to have",L"foxes as heralds.",L"Is that a clue?",L"Almost there now.",L"Good luck!"}}},
 {61,{14,7,18,1,{L"I'll forgive you",L"just this once.",L"Next time I'll",L"send you back to",L"your own world."}}},
 {68,{14,7,18,1,{L"It must have been",L"hard getting here.",L"Since you're here,",L"I'll take you",L"somewhere nice."}}},
 {76,{14,7,18,1,{L"If you think the",L"special stages",L"will be that easy,",L"you're very wrong."}}},
 {85,{14,7,18,1,{L"You look tired.",L"Why not take a",L"little rest?",L"See you next time."}}},
 {92,{14,7,18,1,{L"Don't hold a",L"grudge. It's your",L"own fault for",L"coming this far."}}},
 {100,{14,7,18,1,{L"Incredible! How",L"impressive to have",L"made it this far!",L"I wish you could",L"stay here and",L"never leave..."}}}
 };
 if(scene==TextScene::Warp)for(auto&x:warp)if(x.floor==index)return &x.text;
 if(scene==TextScene::Dialogue&&index>=0&&index<5)return &dialogue[index];
 if(scene==TextScene::Interlude)for(auto&x:interlude)if(x.floor==index)return &x.text;
 if(scene==TextScene::Attract&&index>=0&&index<10)return &attract[index];
 return nullptr;
}
inline void englishCard(uint32_t* pixels,int w,int h,const RetroGraphics& gfx,TextScene scene,int index,int lives=0,int time=0,int bonus=0){
 auto band=[&](int c,int r,int width,int rows,std::vector<std::wstring> text,int start,int step=1){
   translatedBand(pixels,w,h,gfx,c,r,width,rows,text,start,step);
 };
 auto num=[](int x){return std::to_wstring(x);};
 switch(scene){
 case TextScene::Notice:
  band(2,11,28,1,{L"...IN ANOTHER TIME"},11);
  band(2,13,28,1,{L"...IN ANOTHER WORLD"},13);
  band(2,18,28,6,{L"This story takes place",L"in another time",L"and another world."},19,2);break;
 case TextScene::Title:
  if(index>=0){
   auto pal=gfx.palette(4);auto bg=RetroGraphics::argb(pal[0]),fg=RetroGraphics::argb(pal[15]);
   const std::wstring choices[]={L"NEW GAME",L"CONTINUE",L"PRESS START"};
   for(int r=0;r<3;r++){
    const int y=(18+2*r)*8,x=(w-int(choices[r].size())*8)/2;
    eraseTextRect(pixels,w,h,4,18+2*r,24,1,bg);
    spanishLine(pixels,w,h,gfx,x,y,choices[r],fg);
    if(r<2&&r==index)menuCursor(pixels,w,h,gfx,x-16,y,pal);
   }
  }
  break;
 case TextScene::Stage:case TextScene::Retry:
  band(12,3,9,1,{L"SCORE"},3);
  band(5,12,25,3,{L"FLOOR "+num(index)},13);
  band(5,16,25,3,{L"TIME LIMIT: "+num(time)},17);
  band(5,19,25,3,{L"LIVES: "+num(lives)},20);
  break;
 case TextScene::Clear:
  band(12,3,9,1,{L"SCORE"},3);
  band(3,12,27,2,{L"FLOOR "+num(index)+L" CLEARED"},13);
  band(3,16,27,2,{L"TIME LEFT: "+num(time)},17);
  band(3,19,27,2,{L"BONUS: "+num(bonus*100)},20);
  break;
 case TextScene::GameOver:
  band(12,3,9,1,{L"SCORE"},3);
  band(3,10,26,3,{L"GAME OVER"},11);
  band(3,20,26,3,{L"You ran out of strength",L"on floor "+num(index)},20,-10);break;
 case TextScene::EndingCard:
  switch(index){
   case 0:band(2,9,28,2,{L"CONGRATULATIONS!"},10);band(2,17,28,4,{L"You have cleared all",L"the special stages."},17,2);break;
   case 1:band(2,10,28,10,{L"If you cleared the floors",L"from 60 onward without dying",L"you have the skills of",L"a professional player.",L"",L"You have truly mastered",L"this game!"},10,-12);break;
   case 2:band(2,9,28,11,{L"The special stages seem",L"fiendishly difficult.",L"Playing this far earns",L"our deepest respect.",L"",L"The whole team thanks you",L"with all our hearts!"},10,-12);break;
   case 3:band(2,22,28,3,{L"Thank you for your",L"continued support."},22,-10);break;
  }break;
 case TextScene::CampaignCard:
  switch(index){
   case 0:band(2,9,28,4,{L"THE QUEST OF KI"},12);band(2,18,28,2,{L"A GAME STUDIO PRODUCTION"},18);break;
   case 1:band(2,9,28,9,{L"Original story,",L"game design and",L"character creation",L"",L"Masanobu Endo"},9,2);break;
   case 2:band(2,13,28,5,{L"Game programming",L"",L"Thomas Akindo Knight"},13,2);break;
   case 3:band(2,12,28,6,{L"Original character",L"design",L"",L"YOU SHINO"},13,-10);break;
   case 4:band(2,13,28,2,{L"Music composition"},13);band(2,16,28,2,{L"Junko Ozawa"},16);break;
   case 5:band(2,11,28,4,{L"Sound effects and",L"sound programming"},11,2);band(2,16,28,2,{L"Nobuyuki Onoki"},16);break;
   case 6:band(2,6,28,16,{L"Title design and",L"cover illustration",L"Charmy Sonoe",L"",L"Design management",L"Antonio Kuni-chan"},7,2);break;
   case 7:band(2,8,28,14,{L"Production management",L"Moroboshi Hazure",L"",L"Playtesting",L"Yaji Mahal",L"Eiko Murakami"},9,2);break;
   case 8:band(1,6,30,22,{L"MUSIC THEMES",L"Ki's Departure",L"Junko Ozawa",L"Princess Theme",L"Junko Ozawa",L"The Quest of Ki",L"Takeru Hikono",L"I Became a Fish",L"Takeru Hikono",L"Secret Passage",L"Nobuyuki Onoki",L"Congratulations Fanfare",L"Junko Ozawa",L"Ending Title",L"Junko Ozawa",L"Let Us Be Grateful",L"Junko Ozawa"},6,-10);break;
   case 9:band(1,6,30,19,{L"SPECIAL THANKS",L"",L"Haruhisa Yajima",L"Atari's Major Havoc team",L"The Namcot staff",L"Y-kun",L"Hoimi Slime from Dragon Quest",L"Players who tested",L"the game",L"Fans who sent us letters",L"And everyone who helped us"},6,-12);break;
   case 10:band(2,13,28,2,{L"Production"},13);break;
   case 11:band(2,13,28,5,{L"Direction",L"",L"Masanobu Endo"},13,2);break;
   default:break; // Original art/logo cards 12-13.
  }break;
 default:break;
 }
}
}
