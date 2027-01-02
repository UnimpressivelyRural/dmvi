# Changelog

## Unreleased

* New: DMVI in German. With VISE 1.2.5 or newer it follows VISE's language, which is the game's unless you set another one. In any other language DMVI stays in English.
* `LANGUAGE` at the top of `dmvi.luau` sets the language by hand.

## 1.0.0-beta.4

* Fixed: after moving a plate from the front to the back, its empty mount could stay on the front of the car. Now the mount goes where the plate goes, with every shop and extra plate.
* New: plate mount on or off, with R2, RT or F2. It works with every plate, front and back.
* The setting and the shop's own plate mount option follow each other. On a shop plate, DMVI buys the change from the shop at its price. On extra plates it's free.
* Shop plates on the front get a mount there too.
* Fixed: opening the shop's plates page again put the shop's plate over your extra plate. Now the extra one comes back.
* Plate placement and plate mount sit together on the right of the screen, and L3 and R3 are drawn as sticks (LS and RS on Xbox).
* Good to know: not every car or bumper suits a front plate. On some, like the '90 Elegy, it's tilted or looks out of place. Set the placement to back there.
* 11 of the extra plates have better names, after what is printed on them:
  * Leonida Citrus Fields is now Allied Crystal
  * Leonida Red is now We Bite Back
  * Leonida Crimson is now Rusty Brown's
  * United States Yellow is now Alderney
  * Plain White is now San Andreas
  * City Skyline is now Liberty City
  * Desert is now New Austin
  * Desert Sunset is now North Yankton
  * For Official Use Only is now U.S. Government
  * He Must Be Found is now Mister Mangrove
  * Budget Friendly is now Xtra Budget Friendly

## 1.0.0-beta.3

* New: plate placement. The game gives you no say in where your plate goes, and none of the plates its shops sell comes with a front plate. Now you choose with R3, RS or Ctrl: front, back or both.
* New: 56 plate styles that no shop sells, free, as real plates: Traffic, Official, Service, Causes, Brands and Dealer. L3, LS or Tab switches between them and the shop's.
* New: when the game brings your car back with "BOB RU" on it, DMVI puts your text back.
* New: `dmvi-report.txt` replaces `dmvi-log.txt`. It is the one file to send when something goes wrong, and it keeps the last 5 sessions.
* The row of styles stops at its first and last style, and a bar under it shows how far you are.
* Fixed: with Kerosene installed, one press could skip several styles or categories.
* Fixed: on newer versions of Vodka-Continued, plates could show a piece of another picture, the big preview could show another plate, and the shop could react to your buttons while you typed.
* Fixed: the shop's own "Buy and change?" question could show up over DMVI while it was buying a plate. Buying is a little faster too.
* The first open in a session shows its plates sooner: DMVI finds them while you drive.
* The plate page no longer stutters.

## 1.0.0-beta.2

Proper compatibility with Larp-More-Better.

* Fixed: on Larp-More-Better, no plate styles showed up, 5 and 7 letter plates weren't centred, and the game's own button hints stayed on screen.
* The plate styles now show up even if DMVI can't centre plates on your setup.
* Tested on Larp-More-Better and Vodka-Continued, with one download for both.

## 1.0.0-beta.1

The first public beta.

* Type your own plate in the mod shop, up to 8 letters, numbers and spaces.
* All 38 plate styles of game build 1.0.2.1, by category, with a big preview.
* New styles are bought from the shop at its price. Changing only the text is free.
* Plates with 5 and 7 letters sit in the middle.
* Controller and keyboard, with PlayStation and Xbox buttons.
