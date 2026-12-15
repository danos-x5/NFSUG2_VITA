// Bayview Forever's texts in the game's languages, our own wording; see bvf_texts.h.

#include "bvf_texts.h"

namespace ug2 { namespace bvf {

namespace
{

const Texts Table[] = {
    { "EN", ',', "UP/DOWN", "%d IN STORAGE", "STORAGE %d/%d", "STORAGE IS EMPTY",
      "Buy this stock %s for %s?^Your %s goes into storage in your garage.",
      "Take this stock %s?^Your %s goes into storage in your garage.",
      "Put this car in storage?",
      "P.S. My cars are in your garage for whenever I'm not driving them. Use UP/DOWN in your garage's car select.",
      "Rachel: Don't even think about it!^You can drive my car, but my setup stays the way it is.",
      2, "New races keep turning up all over Bayview, and your Garage still lets you race any event from your Career.",
      "PHOTO" },
    { "FR", '\xA0', "HAUT/BAS", "%d AU D\xC9P\xD4T", "D\xC9P\xD4T %d/%d", "D\xC9P\xD4T VIDE",
      "Acheter cette %s de s\xE9rie pour %s\xA0?^Ta %s part au d\xE9p\xF4t de ton garage.",
      "Prendre cette %s de s\xE9rie\xA0?^Ta %s part au d\xE9p\xF4t de ton garage.",
      "Mettre cette voiture au d\xE9p\xF4t\xA0?",
      "P.S. Mes voitures t'attendent dans ton garage quand je ne les conduis pas. HAUT/BAS dans la s\xE9lection de voiture du garage.",
      "Rachel : N'y pense m\xEAme pas\xA0!^Tu peux conduire ma voiture, mais mes r\xE9glages restent comme ils sont.",
      2, "De nouvelles \xE9preuves apparaissent partout dans Bayview, et ton garage te permet toujours de recourir les \xE9preuves de ta Carri\xE8re.",
      "PHOTO" },
    { "DE", '.', "AUF/AB", "%d IM LAGER", "LAGER %d/%d", "LAGER LEER",
      "Diesen Serien-%s f\xFCr %s kaufen?^Dein %s kommt ins Lager deiner Garage.",
      "Diesen Serien-%s nehmen?^Dein %s kommt ins Lager deiner Garage.",
      "Wagen ins Lager stellen?",
      "P.S. Meine Wagen stehen in deiner Garage, wenn ich sie gerade nicht fahre. AUF/AB in der Wagenauswahl der Garage.",
      "Rachel: Nicht mal dran denken!^Du darfst meinen Wagen fahren, aber mein Setup bleibt, wie es ist.",
      2, "\xDC" "berall in Bayview tauchen neue Rennen auf, und in deiner Garage kannst du weiterhin jedes Event deiner Karriere fahren.",
      "FOTO" },
    { "IT", '.', "SU/GI\xD9", "%d IN DEPOSITO", "DEPOSITO %d/%d", "DEPOSITO VUOTO",
      "Comprare questa %s di serie per %s?^La tua %s va nel deposito del tuo garage.",
      "Prendere questa %s di serie?^La tua %s va nel deposito del tuo garage.",
      "Mettere l'auto in deposito?",
      "P.S. Le mie auto sono nel tuo garage quando non le guido io. SU/GI\xD9 nella scelta auto del garage.",
      "Rachel: Non pensarci nemmeno!^Puoi guidare la mia auto, ma la mia messa a punto resta com'\xE8.",
      2, "In tutta Bayview spuntano sempre nuove gare, e dal garage puoi ancora correre ogni evento della tua carriera.",
      "FOTO" },
    { "ES", '.', "ARRIBA/ABAJO", "%d EN EL ALMAC\xC9N", "ALMAC\xC9N %d/%d", "ALMAC\xC9N VAC\xCDO",
      "\xBF" "Comprar este %s de serie por %s?^Tu %s pasa al almac\xE9n de tu garaje.",
      "\xBFQuedarte este %s de serie?^Tu %s pasa al almac\xE9n de tu garaje.",
      "\xBFGuardar este coche en el almac\xE9n?",
      "P.D.: Mis coches est\xE1n en tu garaje cuando no los conduzco. ARRIBA/ABAJO en la selecci\xF3n de coche del garaje.",
      "Rachel: \xA1Ni se te ocurra!^Puedes conducir mi coche, pero mi configuraci\xF3n se queda como est\xE1.",
      3, "Por todo Bayview siguen apareciendo carreras nuevas, y en tu Garaje puedes volver a correr cualquier evento de tu Carrera.",
      "FOTO" },
    { "NL", '.', "OP/NEER", "%d IN OPSLAG", "OPSLAG %d/%d", "OPSLAG IS LEEG",
      "Deze standaard %s kopen voor %s?^Je %s gaat naar de opslag in je garage.",
      "Deze standaard %s nemen?^Je %s gaat naar de opslag in je garage.",
      "Deze wagen in opslag zetten?",
      "P.S. Mijn auto's staan in je garage als ik er zelf niet in rijd. OP/NEER bij de autokeuze in je garage.",
      "Rachel: Denk er niet eens aan!^Je mag in mijn auto rijden, maar mijn afstelling blijft zoals hij is.",
      3, "Overal in Bayview duiken nieuwe races op, en in je Garage kun je nog steeds elk event uit je Carri\xE8re racen.",
      "FOTO" },
    { "SV", '\xA0', "UPP/NER", "%d I F\xD6RR\xC5" "D", "F\xD6RR\xC5" "D %d/%d", "F\xD6RR\xC5" "DET \xC4R TOMT",
      "K\xF6pa denna fabriksnya %s f\xF6r %s?^Din %s st\xE4lls i f\xF6rr\xE5" "d i ditt garage.",
      "Ta denna fabriksnya %s?^Din %s st\xE4lls i f\xF6rr\xE5" "d i ditt garage.",
      "St\xE4lla bilen i f\xF6rr\xE5" "d?",
      "PS. Mina bilar st\xE5r i ditt garage n\xE4r jag inte k\xF6r dem. UPP/NER i garagets bilval.",
      "Rachel: T\xE4nk inte ens tanken!^Du f\xE5r k\xF6ra min bil, men mina inst\xE4llningar f\xF6rblir som de \xE4r.",
      2, "Nya t\xE4vlingar dyker hela tiden upp i Bayview, och i garaget kan du fortfarande k\xF6ra alla t\xE4vlingar fr\xE5n din karri\xE4r.",
      "FOTO" },
    { "DA", '.', "OP/NED", "%d P\xC5 LAGER", "LAGER %d/%d", "LAGERET ER TOMT",
      "K\xF8" "be denne fabriks-%s for %s?^Din %s kommer p\xE5 lager i din garage.",
      "Tage denne fabriks-%s?^Din %s kommer p\xE5 lager i din garage.",
      "S\xE6tte bilen p\xE5 lager?",
      "PS. Mine biler st\xE5r i din garage, n\xE5r jeg ikke selv k\xF8rer i dem. OP/NED i garagens bilvalg.",
      "Rachel: T\xE6nk ikke engang p\xE5 det!^Du m\xE5 k\xF8re i min bil, men min ops\xE6tning forbliver, som den er.",
      2, "Der dukker hele tiden nye l\xF8" "b op i Bayview, og i garagen kan du stadig k\xF8re alle begivenheder fra din karriere.",
      "FOTO" },
};

}

const Texts& texts(int language)
{
    return Table[language >= 0 && language < 8 ? language : 0];
}

}}
