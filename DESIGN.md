# Alkuone — système de design « Nuit boréale »

Interface construite avec **Aurore** (fork de borealis) et son look **Cadran**
(rail, cartes, modales, icônes vectorielles, Sora). Ce fichier décrit le monde
visuel propre à Alkuone, appliqué à tous les écrans.

## Direction

**Thèse.** Le launcher Reboot (rail à gauche, cartes à droite, barre d'action
en bas) posé sur une nuit boréale : un fond bleu nuit profond traversé de
voiles aurora flous (turquoise, glacier, iris) qui dérivent lentement, et des
surfaces en verre givré translucide qui laissent filtrer cette lumière. Le
« blur » est global : chaque écran partage la même nuit, chaque carte, bouton
et modale est du verre.

**Mots-clés.** Calme, nocturne, précis, haut de gamme. Pas de néon agressif,
pas de dégradé dans le texte, pas de bordure gauche colorée.

## Palette (nuit boréale)

| Rôle | Clé | Valeur |
|---|---|---|
| Fond haut | `night.top` | `#0A152A` |
| Fond bas | `night.bottom` | `#04070F` |
| Encre | `ink` | `#EEF4FF` |
| Encre secondaire | `ink.soft` | `#BDCAE0` |
| Encre tertiaire | `ink.muted` | `#8EA0BD` |
| Aurora turquoise | `aurora.teal` | `#2DE2C8` |
| Aurora glacier | `aurora.ice` | `#38BDF8` |
| Aurora iris | `aurora.iris` | `#7C5CFF` |
| Alerte | `amber` | `#FFC257` |
| Erreur | `coral` | `#FF7A7A` |
| Encre sur accent | `on.accent` | `#051320` |

Toutes les encres secondaires sont teintées du bleu de la nuit (jamais de gris
neutre). Le turquoise porte l'état actif / prêt, l'ambre l'état à faire,
l'iris la mise à jour disponible.

## Verre givré (effet global)

`paintGlass` (source/views.cpp) dessine chaque surface :

- ombre portée en deux couches douces (noir 24 + 20 sur 255, décalées vers le bas) ;
- corps translucide : dégradé vertical `rgba(36,54,92,168)` → `rgba(11,19,38,176)` ;
- reflet supérieur : dégradé blanc 24 → 0 sur 55 % de la hauteur ;
- ombre interne basse : noir 34 sur 28 % du bas ;
- filet 1 px en dégradé blanc 52 (haut gauche) → blanc 14 (bas droite).

Le fond est peint par `paintAurora` : dégradé nuit, cinq orbes aurora
(3 gradients radiaux imbriqués chacun pour une décroissance type gaussienne),
voile sombre sur la moitié gauche pour la lisibilité du rail, assombrissement
haut/bas. Avec « réduire les animations » (ou batterie), les voiles sont figés.

Sur OpenGL / GLES (bureau), `paintGlass` et `GlassSidebar` appliquent un vrai flou d'arrière-plan GPU via `nvgBackdropBlur()` d'Aurore/NanoVG (sigma 18–22, saturation 1,2–1,25, teinte nuit). Sur Switch (`deko3d`), où `nvgBackdropBlur()` renvoie `0`, le rendu bascule automatiquement sur le corps en verre givré translucide multicouche (ombres douces, reflet supérieur, biseau spéculaire 1 px et bordure diagonale) sur la nuit boréale déjà diffuse.

L'animation des voiles respecte `effects::motion()` d'Aurore/Cadran (mode dock, mode portable, réduction des animations).

## Focus et mouvement

- Anneau de focus : dégradé turquoise → iris, 2,2 px, halo doux 6 px ; apparaît
  en ~150 ms (lissage exponentiel `FocusTween`, indépendant du framerate).
- Rail : l'item sélectionné porte une pastille de verre teintée turquoise →
  iris et une barre d'indicateur 3 px dégradée turquoise → glacier.
- Bouton primaire : dégradé turquoise → glacier → iris, reflet supérieur,
  lueur turquoise sous le bouton qui s'intensifie au focus ; texte encre nuit.
- Les voiles aurora dérivent sur des cycles de 60 à 100 s (amplitude ~3 %).
- Animations Aurore conservées : clic, modales, toasts, transitions d'activité.

## Typographie

- **Titres, chiffres, boutons, titres de cartes** : Sora Bold (fourni par
  Cadran, `font/sora_bold_latin.ttf`), 15 à 32 px.
- **Texte courant** : police système de la console (Inter sur bureau), 11 à 14 px.
  Poids unique (pas de faux gras).
- Échelle : titre de page 32, titre de bouton primaire 19, titre de carte 15,5–17,
  corps 13–14, métadonnées 11–12,5. Interlignage 1,35 pour les paragraphes.

## Géométrie et rythme

- Rail : 288 px, padding 26/20/16/20, `GlassSidebar` (flou d'arrière-plan + filet droit 1 px).
- Contenu : padding 34/46/26/46 ; titre + pastille version en haut, pages
  superposées (`GONE` sauf la page active).
- Rayons : cartes 16, lignes 14, boutons 14 (primaire) / 12 (ghost), rail 12,
  pastilles et avatar pleins (pilule / cercle).
- Hauteurs : cartes d'accueil 84, lignes Patchs 64, lignes Serveur ≥ 74,
  bouton primaire 54–58, ghost 38–46, pastille 28.
- Espacement : cartes 10, lignes 8, groupes 18–24 ; plus d'air au-dessus des
  titres qu'en dessous.

## Structure des écrans

1. **Jouer** (accueil, calqué sur la capture Reboot) : carte « Version de
   Fortnite » (pastille d'état Prêt / À installer), carte « Options » (chevron
   vers Serveur), carte « Réinitialiser » (bouton ghost + confirmation), barre
   « Lancer Fortnite » pleine largeur en bas.
2. **Patchs** : cinq lignes de statut (NSO, SSL CA, NIFM, hosts, ligne de
   commande) + bouton « Installer / mettre à jour les patchs ».
3. **Serveur** : lignes modifiables (IP, compte, mot de passe, dépôt OTA,
   vérification au démarrage) avec valeur à droite et chevron.
4. **Mise à jour OTA** : version actuelle, dernière version, dépôt, barre de
   progression, boutons Vérifier / Installer / Redémarrer.
5. **Info** : marque, version, description, crédits et licences.

## États et accessibilité

- Boutons : repos, focus (anneau + lueur), clic (animation Aurore), occupé
  (« Installation en cours… », barre de progression), désactivé (bouton masqué
  quand l'action n'a pas lieu d'être).
- Pastilles : point coloré + texte (jamais la couleur seule).
- Dialogues, toasts et erreurs : Cadran (`cadran::ui::notice`, `error`,
  `confirm_danger`, `notify`), qui suivent le thème et la taille de texte.
- Rôles d'accessibilité : CELL sur les cartes focusables, BUTTON sur les
  boutons, le rail et la recherche.

## Fichiers

- `source/views.hpp` / `views.cpp` : palette, `paintAurora`, `paintGlass`,
  `paintFocusRing`, `Shell`, `GlassSidebar`, `GlassCard`, `AuroraButton`, `NavItem`, `Dot`,
  `StatusPill`.
- `source/screen.hpp` / `screen.cpp` : `AlkuoneActivity` et les cinq pages.
- `source/main.cpp` : démarrage Aurore.
- `resources/img/alkuone_mark.png`, `resources/img/alcyone_wordmark.png`, `icon.jpg` : marque « A » et wordmark « ALCYONE » blancs transparents dérivés des visuels fournis, icône NRO sur fond nuit + aurore.
