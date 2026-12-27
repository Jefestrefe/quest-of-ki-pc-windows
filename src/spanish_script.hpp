#pragma once
#include "localization.hpp"
namespace ki {
// Spanish adaptation from the verified original Japanese text. Scenes are
// keyed by original page/floor, never by gameplay state modifications.
inline const LocalText* spanishMessage(TextScene scene,int index){
 static const LocalText attract[]={
 {4,19,28,1,{L"Junto al río Éufrates",L"estaba Babilim, ciudad",L"del rey Marduk. Su pueblo",L"honraba a los dioses,",L"trabajaba y vivía en paz."}},
 {4,19,28,1,{L"El dios Anu les entregó",L"el Cetro de Cristal Azul",L"y lo alzó sobre la ciudad.",L"Su luz prometía abundancia",L"y prosperidad eternas."}},
 {4,19,28,1,{L"Al enterarse, el emperador",L"Balarant, del imperio",L"de Sumar, invadió Babilim.",L"Capturó a sus habitantes",L"y los hizo esclavos."}},
 {4,19,28,1,{L"Para apoderarse del cetro,",L"Balarant mandó construir",L"una torre hasta el cielo.",L"La luz azul quedó oculta;",L"el mundo, en tinieblas",L"y temor."}},
 {4,19,28,1,{L"Ante tal impiedad, Anu",L"lanzó un rayo, destruyó",L"la torre y encerró las",L"almas de los soldados",L"imperiales en el cetro."}},
 {4,19,28,1,{L"Pero en aquel mundo oscuro",L"resurgió Druaga, a quien",L"Ishtar había derrotado.",L"La luz del cetro había",L"sellado su poder."}},
 {4,19,28,1,{L"Al despertar, Druaga",L"reconstruyó la torre con",L"su magia, arrebató del",L"cielo el cetro y lo ocultó",L"en el piso más alto."}},
 {4,19,28,1,{L"Ishtar, al ver aquello,",L"habló a Ki, sacerdotisa",L"al servicio del rey:",L"Ki, para salvar el mundo,",L"alguien debe recuperar",L"el cetro de la torre."}},
 {4,19,28,1,{L"Te daré una tiara mágica",L"que convierte tu valor",L"en ligereza. A los puros",L"de corazón les llegará",L"ayuda. ¡Ve, Ki!"}},
 {4,19,28,1,{L"Así, Ki se dirigió a la",L"peligrosa torre de Druaga.",L"Y ahora comienza...",L"¡la aventura de Ki!"}}
 };
 static const LocalText dialogue[]={
 {4,19,28,1,{L"Ki llegó así al último",L"piso de la torre, pero",L"sucumbió a la magia de",L"Druaga y, por desgracia,",L"fue convertida en piedra."}},
 {4,19,28,1,{L"El Cetro de Cristal Azul",L"se dividió en dos cetros,",L"rojo y verde. Perdió su",L"poder y los caballeros",L"del imperio, antes sellados,",L"volvieron a la vida."}},
 {4,19,28,1,{L"Quox, el dragón que era",L"el espíritu del cetro,",L"se dividió en dos: Dragón",L"Plateado y Dragón Negro.",L"Druaga le arrebató su",L"corazón justo."}},
 {4,19,28,1,{L"La historia continúa en",L"La Torre de Druaga, donde",L"Gil, amado de Ki, vence",L"a Druaga y rescata a Ki..."}},
 {4,19,28,1,{L"Aún puedes disfrutar de",L"las fases especiales.",L"¡Muchas gracias!"}}
 };
 struct FloorText{int floor;LocalText text;};
 static const FloorText interlude[]={
 {1,{5,6,15,1,{L"¡Vamos, Ki!",L"Comienza tu",L"aventura. Toma",L"la llave, cruza",L"la puerta y",L"sube al",L"siguiente piso."}}},
 {2,{5,6,15,1,{L"¡Pulsa A para",L"saltar! Vigila",L"también el",L"tiempo que",L"queda arriba a",L"la derecha."}}},
 {3,{5,6,15,1,{L"Mantén pulsado",L"A para saltar",L"más alto.",L"Esfuérzate, sin",L"excederte."}}},
 {4,{5,6,15,1,{L"Pulsa B para",L"correr más",L"rápido. No te",L"apresures tanto",L"que choques."}}},
 {7,{5,6,15,1,{L"Si consigues el",L"Ala, podrás",L"saltar incluso",L"en el aire."}}},
 {11,{5,6,15,1,{L"Calcula bien",L"cuándo pasar",L"ante el fuego",L"de la",L"salamandra."}}},
 {13,{5,6,15,1,{L"La barrera te",L"protegerá una",L"sola vez."}}},
 {14,{5,6,15,1,{L"Si pisas el",L"suelo de púas,",L"perderás una",L"vida."}}},
 {16,{5,6,15,1,{L"Ten cuidado",L"también con los",L"enemigos",L"invisibles."}}},
 {23,{5,6,15,1,{L"Hay algo que",L"los vampiros",L"detestan."}}},
 {33,{5,6,15,1,{L"La barrera no",L"sirve contra",L"los fuegos",L"fatuos."}}},
 {41,{5,6,15,1,{L"Los ojos del",L"basilisco",L"irradian una",L"luz maligna.",L"¡No los mires!"}}},
 {48,{5,6,15,1,{L"No solo cuides",L"tus pies;",L"vigila también",L"tu cabeza."}}},
 {59,{5,6,15,1,{L"¡Buen trabajo!",L"Tras superar",L"este piso,",L"llegarás por",L"fin a la cima."}}},
 {61,{5,6,15,1,{L"¡Comienzan las",L"fases",L"especiales! Ya",L"no tengo más",L"consejos que",L"darte.",L"Concéntrate y",L"trata de",L"superarlas sin",L"morir."}}},
 {66,{5,6,15,1,{L"A veces, jugar",L"a esto",L"beneficia al",L"tonelero. A eso",L"lo llamamos",L"relación de",L"causa y efecto."}}},
 {70,{5,6,15,1,{L"¡Ki! Date la",L"vuelta.",L"Mirándote bien,",L"¡eres igualita",L"a la piedra",L"angular de",L"Genpei Toma",L"Den!"}}},
 {74,{5,6,15,1,{L"Para una cita,",L"nada mejor que",L"Italian Tomato.",L"Recomiendo el",L"pastel de queso",L"frío de 400",L"yenes. ¡El",L"risotto también",L"es brillante!"}}},
 {79,{5,6,15,1,{L"Gracias a ti,",L"el mundo vuelve",L"a estar en paz.",L"Ya no eres mi",L"sirvienta.",L"Desde ahora,",L"protege al",L"mundo como",L"diosa de la",L"guerra.",L"",L"¡Mentira,",L"mentira!"}}},
 {83,{5,6,15,1,{L"¡Con tanta",L"nieve, quédate",L"tranquila en",L"casa,",L"durmiendo!",L"",L"Mi señor, por",L"la gran nevada",L"no podemos",L"salir a",L"combatir."}}},
 {88,{5,6,15,1,{L"Aún te queda un",L"camino difícil.",L"Si lo pasas",L"mal, acuérdate",L"de mí y sigue.",L"¡Te regalo una",L"caja del tesoro",L"como recuerdo!",L"¡Hasta luego!"}}},
 {92,{5,6,15,1,{L"¡Oh, valiente",L"Ki! ¡Haber",L"muerto así!",L"¡Qué",L"pueblerina!",L"",L"Perdona; solo",L"bromeaba."}}},
 {96,{5,6,15,1,{L"¡Naa-hoo, The",L"World! Yo",L"también quería",L"decirlo."}}},
 {100,{5,6,15,1,{L"Las fases",L"especiales que",L"tanto hemos",L"disfrutado",L"llegan a su",L"fin; es hora de",L"despedirnos. Su",L"anfitriona fue",L"Ishtar, diosa",L"del amor. ¡Que",L"les vaya muy",L"bien!"}}}
 };
 static const FloorText warp[]={
 {1,{14,7,18,1,{L"¡Hola! Tú eres",L"Ki, ¿verdad? Soy",L"Quox, un dragón",L"que vive en esta",L"torre. La diosa",L"Ishtar me habló",L"de ti. Te dejaré",L"usar mi pasadizo",L"secreto. ¡Ánimo!"}}},
 {6,{14,7,18,1,{L"Con el Ala, si",L"pulsas y sueltas",L"el botón, podrás",L"flotar en el",L"aire. ¡Ánimo!"}}},
 {11,{14,7,18,1,{L"Si el hueco del",L"suelo es pequeño,",L"puedes pasar",L"corriendo.",L"¡Ánimo!"}}},
 {19,{14,7,18,1,{L"Si consigues",L"Silencio, ya no",L"saldrán hechizos",L"ni llamas.",L"¡Ánimo!"}}},
 {28,{14,7,18,1,{L"En los cofres hay",L"cosas que no",L"debes tomar y",L"otras que no",L"necesitas.",L"¡Ánimo!"}}},
 {37,{14,7,18,1,{L"En la estatua del",L"basilisco se",L"halla la",L"maldición del",L"basilisco",L"derrotado por el",L"héroe Enki. Ten",L"cuidado. ¡Ánimo!"}}},
 {44,{14,7,18,1,{L"Hay lugares que",L"solo podrás",L"atravesar si te",L"golpeas la cabeza",L"a propósito y te",L"agachas. Calcula",L"bien el momento.",L"¡Ánimo!"}}},
 {51,{14,7,18,1,{L"Si consigues el",L"Cetro de Cristal",L"Azul, podrás usar",L"magia. Por",L"cierto, dicen que",L"los mensajeros de",L"Inari son zorros.",L"¿Te ha servido de",L"pista? Ya falta",L"poco. ¡Ánimo!"}}},
 {61,{14,7,18,1,{L"Te perdono solo",L"esta vez, pero la",L"próxima te",L"arrojaré al mundo",L"de donde viniste."}}},
 {68,{14,7,18,1,{L"Llegar hasta aquí",L"debió ser",L"difícil. Ya que",L"estás aquí, te",L"llevaré a un buen",L"lugar."}}},
 {76,{14,7,18,1,{L"Si piensas que",L"superar las fases",L"especiales será",L"tan fácil, estás",L"muy equivocada."}}},
 {85,{14,7,18,1,{L"Pareces muy",L"cansada. ¿Por qué",L"no descansas un",L"poco? Hasta la",L"próxima."}}},
 {92,{14,7,18,1,{L"No me guardes",L"rencor. La culpa",L"es tuya por haber",L"llegado hasta",L"aquí."}}},
 {100,{14,7,18,1,{L"¡Increíble! ¡Qué",L"impresionante",L"haber llegado",L"hasta aquí! Me",L"gustaría que te",L"quedaras y no",L"fueras a ningún",L"lado..."}}},
 };
 if(scene==TextScene::Warp)for(auto&x:warp)if(x.floor==index)return &x.text;
 if(scene==TextScene::Dialogue&&index>=0&&index<5)return &dialogue[index];
 if(scene==TextScene::Interlude)for(auto&x:interlude)if(x.floor==index)return &x.text;
 if(scene==TextScene::Attract&&index>=0&&index<10)return &attract[index];
 return nullptr;
}
inline void spanishCard(uint32_t* pixels,int w,int h,const RetroGraphics& gfx,TextScene scene,int index,int lives=0,int time=0,int bonus=0){
 auto band=[&](int c,int r,int width,int rows,std::vector<std::wstring> text,int start,int step=1){
   translatedBand(pixels,w,h,gfx,c,r,width,rows,text,start,step);
 };
 auto num=[](int x){return std::to_wstring(x);};
 switch(scene){
 case TextScene::Notice:
  band(2,11,28,1,{L"...EN OTRO TIEMPO"},11);
  band(2,13,28,1,{L"...EN OTRO MUNDO"},13);
  band(2,18,28,6,{L"Esta historia sucede",L"en otro tiempo",L"y en otro mundo."},19,2);break;
 case TextScene::Title:
  if(index>=0){
   auto pal=gfx.palette(4);auto bg=RetroGraphics::argb(pal[0]),fg=RetroGraphics::argb(pal[15]);
   const std::wstring choices[]={L"NUEVA PARTIDA",L"CONTINUAR",L"PULSA START"};
   for(int r=0;r<3;r++){
    const int y=(18+2*r)*8,x=(w-int(choices[r].size())*8)/2;
    eraseTextRect(pixels,w,h,4,18+2*r,24,1,bg);
    spanishLine(pixels,w,h,gfx,x,y,choices[r],fg);
    if(r<2&&r==index)menuCursor(pixels,w,h,gfx,x-16,y,pal);
   }
  }
  break;
 case TextScene::Stage:case TextScene::Retry:
  band(12,3,9,1,{L"PUNTOS"},3);
  band(5,12,25,3,{L"PISO "+num(index)},13);
  band(5,16,25,3,{L"TIEMPO LÍMITE: "+num(time)},17);
  band(5,19,25,3,{L"VIDAS: "+num(lives)},20);
  break;
 case TextScene::Clear:
  band(12,3,9,1,{L"PUNTOS"},3);
  band(3,12,27,2,{L"SUPERASTE EL PISO "+num(index)},13);
  band(3,16,27,2,{L"TIEMPO RESTANTE: "+num(time)},17);
  band(3,19,27,2,{L"BONIFICACIÓN: "+num(bonus*100)},20);
  break;
 case TextScene::GameOver:
  band(12,3,9,1,{L"PUNTOS"},3);
  band(3,10,26,3,{L"FIN DE LA PARTIDA"},11);
  band(3,20,26,3,{L"Agotaste tus fuerzas",L"en el piso "+num(index)},20,-10);break;
 case TextScene::EndingCard:
  switch(index){
   case 0:band(2,9,28,2,{L"¡FELICIDADES!"},10);band(2,17,28,4,{L"Has superado con éxito",L"todas las fases especiales."},17,2);break;
   case 1:band(2,10,28,10,{L"Si superaste los pisos",L"a partir del 60 sin morir,",L"tienes la destreza de",L"un jugador profesional.",L"",L"¡Realmente has dominado",L"este juego!"},10,-12);break;
   case 2:band(2,9,28,11,{L"Las fases especiales parecen",L"endiabladamente difíciles.",L"Que hayas jugado hasta aquí",L"merece todo nuestro respeto.",L"",L"¡El equipo te lo agradece",L"profundamente!"},10,-12);break;
   case 3:band(2,22,28,3,{L"Gracias por seguir",L"apoyándonos."},22,-10);break;
  }break;
 case TextScene::CampaignCard:
  switch(index){
  case 0:band(2,9,28,4,{L"LA AVENTURA DE KI"},12);band(2,18,28,2,{L"UNA OBRA DE GAME STUDIO"},18);break;
  case 1:band(2,9,28,9,{L"Historia original,",L"diseño del juego y",L"creación de personajes",L"",L"Masanobu Endo"},9,2);break;
  case 2:band(2,13,28,5,{L"Programación del juego",L"",L"Thomas Akindo Knight"},13,2);break;
  case 3:band(2,12,28,6,{L"Diseño original",L"de personajes",L"",L"YOU SHINO"},13,-10);break;
  case 4:band(2,13,28,2,{L"Composición sonora"},13);band(2,16,28,2,{L"Junko Ozawa"},16);break;
  case 5:band(2,11,28,4,{L"Efectos sonoros y",L"programación de sonido"},11,2);band(2,16,28,2,{L"Nobuyuki Onoki"},16);break;
  case 6:band(2,6,28,16,{L"Diseño de título e",L"ilustración de portada",L"Charmy Sonoe",L"",L"Gestión del diseño",L"Antonio Kuni-chan"},7,2);break;
  case 7:band(2,8,28,14,{L"Gestión de producción",L"Moroboshi Hazure",L"",L"Pruebas de juego",L"Yaji Mahal",L"Eiko Murakami"},9,2);break;
  case 8:band(1,6,30,22,{L"TEMAS MUSICALES",L"La partida de Ki",L"Junko Ozawa",L"Tema de la princesa",L"Junko Ozawa",L"The Quest of Ki",L"Takeru Hikono",L"Me convertí en un pez",L"Takeru Hikono",L"Pasadizo secreto",L"Nobuyuki Onoki",L"Fanfarria de felicitación",L"Junko Ozawa",L"Título final",L"Junko Ozawa",L"Apreciemos la gratitud",L"Junko Ozawa"},6,-10);break;
  case 9:band(1,6,30,19,{L"AGRADECIMIENTOS ESPECIALES",L"",L"Haruhisa Yajima",L"Equipo de Major Havoc de Atari",L"Personal de Namcot",L"Y-kun",L"Hoimi Slime de Dragon Quest",L"Jugadores que probaron",L"el juego",L"Fans que enviaron sus cartas",L"Y a todos los que nos ayudaron"},6,-12);break;
  case 10:band(2,13,28,2,{L"Producción"},13);break;
  case 11:band(2,13,28,5,{L"Dirección",L"",L"Masanobu Endo"},13,2);break;
  default:break; // Logo/art cards 12–13 remain original.
  }break;
 default:break;
 }
}
}
