# NT's effects in 012's moves: which moves match

What is drawn only: hits, times, reach, sounds stay 012's (`tools/ntmod/move_effects.py`, `shapes.only_drawn`). What shows how far a move reaches, or warns of it, stays 012's.
**Close** = someone who knows one game recognises the same move in the other. Read from both games' files (012: named actions, their effects, hits and projectiles; NT: motions, effects, bursts,
projectiles), not from films of NT. "Not close" also covers moves with one name that do not look alike.

NT's hits: nearly every HP hit is one shared burst (`hit_hp`, 26 fighters), brave hits are three sizes of another (`hit_brave_s/m/l` + `hit_cut`). `hp_burst` is the first; the brave hits are
the `nt-hits` mod's business. An HP burst goes in with its move, where that hit effect belongs to that move alone.

State: **built** (in `MOVES`, filmed or being filmed), **next**, **later** (close, but the hard part is named), **no**.

| fighter | 012 move | NT move (effect) | what NT draws | state |
|---|---|---|---|---|
| Warrior of Light | Shield of Light | Shield of Light (`solshield_00`) | a tall shield of golden light, HP burst | built; 012's ring stays |
| | Ultimate Shield | Ultimate Shield (`ultimateshield_*`) | shield, own burst | built, see below |
| | Shining Wave | wave of light | beam, golden fire | built, see below |
| | Radiant Sword | swords of light | 012's own has NT's look already | left out |
| | Red, Blue, White Fang | none | | no |
| Garland | Earthquake | Earthquake (`earthquake_00_exp`) | a red flash, a white-gold burst, pillars of gold and crimson light, black rocks thrown up | built, over 012's own effects, which all stay |
| | Blaze | Blaze (`honoo_*`) | NT: a pillar round him; 012: fire balls | no |
| | Cyclone, Tsunami, Thundaga | Tsunami and Cyclone are not found by name; `thunga_*` | lightning | Thundaga: later |
| | Round Edge, Twist Drill, .. | the same weapon forms | blade arcs only | later (trails) |
| Firion | Straightarrow | Straightarrow (`straight_*`) | arrow of light with a shock cone | next |
| | Lord of Arms, Weaponsmaster | Lord of Arms (`loa_*`) | red glow on each weapon | later (sits on the weapons) |
| | Magic Arts | fire bow, ice tornado | other shapes | no |
| The Emperor | Flare | Flare (`fire_01_bullet`), its bursts Blue Soul and Red Soul (`flareblue_*`, `flarered_*`) | a ball of fire that turns against itself; NT's is red and blue at once, here blue on the ground and red in the air: 012's colours, which tell the one that follows from the other | built |
| | Light Crest | Light Crest (`lightcrest_00_sign`) | rings of golden script | built |
| | Thunder Crest | Thunder Crest (`thundercrest_*`) | a small star of blue-green lightning over a circle | no: built and taken out, 012's own looks better |
| | Starfall | Starfall (`meteor_*`) | meteor; 012's comes in steps | later |
| | Mine, Landmine | Mine (`mine_*`) | violet floating mine | next (Mine) |
| | Dreary Cell | none | | no |
| Onion Knight | Blizzard, Thunder, Firaga | blizzard, fire bullets | ice, fire | next (Blizzard) |
| | Swordshower | `slash_00_multi` | many cuts | later (trails) |
| | Comet, Quake | none | | no |
| Cloud of Darkness | Wide-Angle, Anti-air, Fusillade, .. Particle Beam | Wide-angle (`wideangle_*`), Shotgun, Raid beams | beams of violet light | next (Wide-Angle) |
| | Tentacle of Pain, .. | tentacles | trails | later |
| Cecil | Searchlight | Searchlight (`searchlight_*`) | bits of light that shoot | next |
| | Soul Eater | Soul Eater (`souleater_*`) | a violet flash and smoke, a dark orb with a violet rim, a large violet blast; the blast is also the EX burst's | built, over 012's own effects, which all stay |
| | Dark Flame | Dark Flame (`darkflame_*`) | violet pillars out of a pool of light, blue-white and dark fire | built, over 012's own effects, which all stay |
| | Saint's Fall, Radiant Wings, Paladin Force | the same (`saintsfall_*`, `radiantwings_*`, `paladinforce_*`) | cone of light, wings | next (Saint's Fall) |
| | Dark Cannon, Shadow Lance | none | | no |
| Kain | Gungnir | Gungnir (`gungnir_*`) | the lance as a bolt of blue light | next |
| | Cyclone | Cyclone (`cyclone_*`) | tornado | built, see below |
| | Jump, Dragon's Fang, .. | none with its own picture | | no |
| Golbez | Genesis Rock | Genesis Rock (`genesisrock_*`) | the rock is NT's already (`shapes.py`); charge, shot, burst are not | next |
| | Nightglow | Nightglow (`nightglow_*`) | NT: many bolts; 012: a hammer of energy | no |
| | Attack, Gravity, Float System | none | | no |
| Bartz | Holy, Flare | none | | no |
| | Solid Ascension, .. | none (NT has jobs) | | no |
| Exdeath | Delta Attack | Delta Attack (`delta_*`) | circle and three beams | built; the beam is as long and the seal as wide as in 012, the hit sparks are 012's |
| | Almagest | Almagest (`almagest_*`) | cyan flash with a long streak, a black ball as large as the view, teal glow on him, white light breaks it into large black pieces | built and taken out: the user keeps 012's |
| | Black Hole | Black Hole (`blackhole_02_hole`) | a black ball that light falls into | built and taken out: the user keeps 012's |
| | Vacuum Wave | Vacuum Wave (`vacuumwave_*`) | crescents of wind | built and taken out: in play it cannot be told from 012's |
| | Maelstrom | Maelstrom (`maelstrom_*`) | black whirl | later: its storm does not appear when the action is forced, so it cannot be filmed yet |
| | Omni Block, .. guards | All Guard | 012's guards draw little | later |
| | Sword Dance, Hurricane, Grand Cross | none | | no |
| Terra | Meltdown | Meltdown (`magic_meltdown_a`) | red fire gathers, a fireball, a large blast | built; the flash at the shot and the blue light on the hands are 012's |
| | Holy, Holy Combo | Holy (`magic_holy_*`) | white balls under a star, pink ring round her | built |
| | Graviga | Graviga (`magic_graviga_*`) | bright ring in violet smoke, thick black lines that come out of it and bend over; where it stops, all of it falls into one point that goes out in a thin streak. 012 starts its hit effect at every hit, so that one is only light | built |
| | Tornado | Tornado (`magic_tornado_*`) | green tornado | no: NT's is weaker than 012's |
| | Fire, Firaga, Thundara | Fira, Thundara | fire, lightning | later |
| | Ultima, Flood, Meteor | none for her | | no |
| Kefka | Forsaken Null, Havoc Wing, Hyperdrive, Trine | the same (`msing`: NT's Missing, `havocwing_*`, `hyperdrive_*`, `trine_*`) | wings of light; violet shot; golden triangles that fly apart; beams, and NT's heart 1 m before him | built; Hyperdrive with NT's own motion (`poses.py` ATTACKS); Forsaken Null: only the explosion is NT's, gone when 012's is |
| | Ultima | Ultima (`ultima_*`) | violet balls in a bright rim | built |
| | Extra-Crispy Firaga, Zap-Trap Thundaga | `firaga_*`, `thundaga_*` | fire, lightning bits | later |
| | Meteor | `meteor_*` | NT opens space first | later |
| Cloud | Blade Beam | Blade Beam (`hakougeki_*`) | crescent of blue light, column where it hits | built |
| | Cross-slash | Cross-slash (`crossslash_00_slash`) | gold, fiery arcs | built; the four strokes of the sign are 012's |
| | Climhazzard, Braver, Finishing Touch | `climhazzard`, `braver_exp`, `garyou_*` | arc; burst; whirl of wind | Braver, Finishing Touch: built, see below; Climhazzard: next |
| | Meteorain | Meteorain (`meteorain_*`) | burning rocks, pillars of fire | built, see below |
| | Omnislash Version 5, Firaga | an Omnislash of another kind; none | | no |
| Tifa | Meteor Strike, Meteor Crusher, Meteodrive | `strike_*`, `crusher_*`, `drive_*` | shocks, own bursts | next |
| | Waterkick, Dolphin Blow, Somersault, Moonsault Kick | `waterkick_*`, `dolphin_*`, `somersault_*`, `moonsalto_*` | water, arcs | Dolphin Blow: built, see below; Waterkick: next |
| | Blizzard, Blizzaga | `blizzaga_*` | ice | next |
| Sephiroth | Shadow Flare | Shadow Flare (`shadowflare_00_sign`) | dark balls round the enemy, one that swallows | built |
| | Scintilla | Scintilla (`scintilla_*`) | shell of light, own burst | no: 012's looks the same |
| | Octaslash | Octaslash (`octaslash_*`) | many arcs, own burst | next |
| | Hell's Gate, Heaven's Light | the same (`hellsgate_*`, `heavenslight_*`) | shock on the floor; pillar of cuts | next |
| | Black Materia | the meteor is NT's already | | built before |
| Squall | Fated Circle | the same (`fatedcircle_*`) | a fiery ring of the blade, a ring of blasts | built, over 012's own effects, which all stay |
| | Rough Divide, Thunder Barret | the same (`hp_roughdivide_*`, `thunderbarret_*`) | fire along the blade; lightning shot | next |
| | Blasting Zone | the same (`blastingzone_*`) | see the second table | built |
| Ultimecia | Knight's Blade, Axe, Arrow, Lance | blade, ax, arrow, javelin | NT's own weapons, each with light of its colour | built, all four |
| | Great Attractor, Apocalypse, Hell's Judgement | the same (`attractor_*`, `apocalypse_*`, `helljudgement_*`) | black hole; green circle; orange circle | Apocalypse built (012's ring, how far it reaches, stays); Hell's Judgement: no, 012's is as good; Great Attractor later: the test cannot charge it |
| | Shockwave Pulsar | Shockwave Pulsar (`pulsar_*`) | black ball | next |
| Zidane | Free Energy | Free Energy (`energy_00_shoot`, `energy_01_exp`) | charge: a cyan flash in a teal ball, a long streak, yellow smoke; throw: a dark ring, a blue bubble, a blinding white ball | built and taken out: the user keeps 012's |
| | Tidal Flame | Tidal Flame (`tidal_03_fire`) | cyan flash, a tall pillar of fire | built, over 012's own effects, which all stay |
| | Shift Break | another move in NT | | no |
| | Stellar Circle 5 | the same | whirl | built, see below |
| | Grand Lethal | the same | empty in NT's files | left out |
| | Meo Twister, Scoop Art | the same names | whirl | next |
| | Solution 9 | `solution_*`: another move | | no |
| Kuja | Seraphic Star, Flare Star, Force Symphony, Ultima | Holy Star, Flare Storm, Force Symphony, Ultima | white and red balls; both at once; blue burst | Seraphic Star built; Flare Star and Ultima built and taken out, weaker than 012's; Force Symphony next |
| | Strike Energy, Snatch Blow, Ring Holy, .. | none that is the same | | no |
| Tidus | Energy Rain, Spiral Cut, Jecht Shot, Sphere Shot | the same (`energyrain_*`, `spiralcut_*`, `jechtshot_*`, `sphereshot_*`) | rain of blue bolts; ring; ball with water | next |
| | Slice & Dice, Quick Hit | Charge & Assault, Quick Trick | other moves | no |
| Yuna | Impulse, Heavenly Strike, Aerospark, Hellfire, .. | `impulse_*`, `heavenly_*`, `aerospark_*`; no summons of attack | black balls; ice; wind blades | next (these three, NT's names) |
| Jecht | Jecht Blade | the same (`blade_*`) | a flash of fire, a yellow-white burst at the last blow, floating fire | built, over 012's own effects, which all stay |
| | Jecht Beam | the same (`beam_*`) | a ball of violet light with lightning, a white and violet burst, rings | built, over 012's own effects, which all stay |
| | Ultimate Jecht Shot | the same (`jechtshot_*`) | fire ball | next |
| | Triumphant Grasp | `finger_*` | red aura of the hand | next |
| | Jecht Rush, Stream, Block | the same | arcs, impacts | later |
| Shantotto | Retribution | Retribution (`retribution_*`) | bands of pink and violet light swirl in, a white and violet burst | built, over 012's own effects, which all stay |
| | Spirit Magic (six) | six ancient magics of other shapes | | later |
| Vaan | Cataclysm, Torrent, Inferno, Windburst | Red Spiral, Deep Hazard, .. (his Quickenings) | other moves | no |
| Lightning | Razor Gale | the same (`razorgale_*`) | a red flash, a violet ball of wind, petals | built, over 012's own effects, which all stay |
| | Thunderfall | the same (`thunderfall_*`) | a red flash, a blue column, bolts, petals; its bolts are also Lightning Strike's and the EX burst's | built, over 012's own effects, which all stay |
| | Crushing Blow | the same (`crushingblow_*`) | a red flash, a cone of light, petals, pale copies of her left along the dash | built, over 012's own effects, which all stay |
| | Lightning Strike | the same (`lightningstrike*`) | a red flash, a ring of blue-white strikes; its hit is also the EX burst's | built, over 012's own effects, which all stay |
| | Army of One | not found by name | | no |
| | Fire, Watera, Aerora, Thundaga | the same spells of the shared set | | later |
| Gabranth | Execution | the same (`execution_*`) | a red flash, a burning flight, a fiery blast | built, over 012's own effects, which all stay |
| | Hatred | the same (`hatred_*`) | a sign on the floor, a white-pink star with crossed rays | built, over 012's own effects, which all stay |
| | Innocence | not found by name | | no |
| | Aero, Circle of Judgment | `aero_*`; none | wind | later |
| Feral Chaos, Laguna, Prishe, Gilgamesh, .. | | not among the 27, or not in NT | | no |
| Sephiroth | Octaslash | the same | | dropped by the user: 012's own stays |
| Jecht | Ultimate Jecht Shot | Jecht Meteor (`jechtshot_03_exp`) | a red-orange flash, fire at the kick, a yellow-white burst with black rocks; NT's rock (`shapes.py`) | built, over 012's own effects, which all stay; approved |
| Golbez | Genesis Rock | `genesisrock_*` | a blue flash with yellow and blue lightning; violet light round the rocks; a violet and white burst with yellow-brown smoke | built, over 012's own effects, which all stay |
| Cecil | Paladin Force | `paladinforce_*` | an orb of violet glass at his hand, blue-white light where he cuts, a star of light round him as he dives, blades of light that shoot up at the end; the HP half is an action of its own (2209) | built, over 012's own effects, which all stay |
| Jecht | Triumphant Grasp | `finger_*` | a red-orange flash, violet light in his hand, a violet cloud with black rocks | built, over 012's own effects, which all stay |
| Squall | Blasting Zone | `blastingzone_*` | no flash: pink lightning and golden wind over the floor, a thin blade of light with lightning, small hits; he stays in sight | built, over 012's own effects, which all stay |
| Squall | Rough Divide | FF8's own move, not NT's | walls of cyan light he leaps out of, blue-violet light along the blade, whirls of light, a slanting violet and gold column and dark stone where he cuts | built, over 012's own effects, which all stay |
| Tidus | Jecht Shot | `jechtshot_*` | wind round him, small needles and two thin rings at each kick | built, over 012's own effects, which all stay |
| Sephiroth | Hell's Gate | NT: Hell's Gate | green shafts of light as he falls (an added effect, `NT_GATE_SEV200`); where he lands blades of green-white light lean out of the floor, dark rocks, green smoke. The quick landing is an effect of its own (`QUAKE_CANCEL`) | built, over 012's own effects; held down to the floor (`QUAKE_BODY`) NT's own slabs of rock (meshes 64 to 66, picture 121) stand in the place of 012's (its piece 3; piece 0, its crater, is in NT's rock too), as tall, and seen from inside the ring only, as 012's are; its stones fly; stopped in the air there is no rock |
| Sephiroth | Heaven's Light | NT: Heaven's Light | a star and motes on the blade, a tall soft column of pale blue and green light | built, over 012's own effects, which all stay |
| Cecil | Searchlight | NT: Searchlight | a ball of violet glass in thin rings at his hand, a small white light in the air that shoots blue-white ones | built, over 012's own effects, which all stay |
| Tidus | Spiral Cut | NT: Spiral Cut | wind round him (also in two of his other leaps); a pink, violet and orange cloud, a red ring of wind and dark stones where he lands | built, over 012's own effects, which all stay; blue see-through copies of him stay along the leap (`NT_GHOSTS_TEN100`, on the fighter himself and not on `trans_include`: that bone holds the way a second time) |
| Firion | Straightarrow | NT: Bullseye | 012's effects of it are `P0021_SH_*`, not `F_ALLOW_*`: a blue-green star at his hand, a long thin arrow, a wide line of light and white splinters at the hit | built, over 012's own effects, which all stay |
| Squall | Thunder Barret | NT: Lightning Shot | a star in his hand, lightning out of the sky, forked lightning round the one it hits | built, over 012's own effects, which all stay |
| Cloud | Braver | NT: Braver | blue-green light along the sword; cyan light out of the floor, wisps of wind and stones | built, over 012's own effects, which all stay |
| Kuja | Flare Star | NT: Flare Star | NT's own pieces: violet and red star with a level streak and pink lightning; balls of white fire in a red net; they burst in a shell of red and pink fire with rays, violet motes stay | built; the balls (`FLARESTAR_BALL_CHAGE`, `FLARESTAR_BALL`) are in the place of 012's, the rest over 012's own |
| Kuja | Ultima | NT: Ultima | violet flash; magenta balls fall with a tail and burst small; magenta burst and clouds at the end. No column of light: it shows where he is | built, over 012's own effects, which all stay |
| Ultimecia | Shockwave Pulsar | NT: Shockwave Pulsar | NT's own pieces: a white ball in a white star at her hand, which turns to polished metal with a white rim while NT's rays come in one after another from its middle, and flies; cream burst in a golden shell with rays and black cracks. The burst is `PARSER_BOM` and `PARSER_BOM_GROUND` | built, over 012's own effects, which all stay |
| Ultimecia | Hell's Judgment | NT: Hell's Judgment | pink lights at her hands; NT's magic circle, as wide as 012's, with two of the four words of NT's writing twice as large, blue light from the letters' outline, a violet veil and ribbon | built; the circle is in the place of 012's (pieces 0-5 of `HELLJ_ARIA`), the rest over 012's own |
| Cecil | Saint's Fall | the same | a ball of violet glass with a crescent, blue-white light behind him, a blue-white burst with white splinters as he lands; the hit is also in the EX burst | built, over 012's own effects, which all stay; approved |
| Tidus | Energy Rain | the same | NT's narrow white and gold beams out of the floor, a violet glass ball with lightning, white and violet bolts, a burst with black splinters | built, over 012's own effects, which all stay; approved |
| Tifa | Meteodrive | the same | a red flash, white-gold rays, a golden streak, a burst and a pillar of fire; the burst is also that of her other dives | built, over 012's own effects, which all stay; approved |
| Kain | Gungnir | the same (`gungnir_05_exp_lv1`) | a violet flash with thin blue-white lines, the lance glows gold, a white flash and a ball of yellow fire | built, over 012's own effects, which all stay; approved |
| Warrior of Light | Ultimate Shield | the same | a violet glow in the shield, crescents and arcs of light at the blow, a burst with lightning | built, over 012's own effects, which all stay; approved. The first hit is shared with Radiant Sword and stays 012's |
| Warrior of Light | Shining Wave | the same | a violet beam and golden fire where the wave rises | built, over 012's own effects, which all stay; approved |
| Zidane | Stellar Circle 5 | the same | NT's whirl: a blue funnel with lightning, a violet one inside, crescents at the end; 012's script stays | built, over 012's own effects, which all stay; approved |
| Cloud | Finishing Touch | the same | a grey whirlwind round him with teal in it, bows of wind at each hit | built, over 012's own effects, which all stay |
| Cloud | Meteorain | the same | NT's burning rock in the place of 012's, as large; red fire and a teal flash round him; pillars of fire and lumps of hot rock where one lands | built, over 012's own effects, which stay but for the rock |
| Kain | Cyclone | the same | a green ball of wind out of the lance, rings of wind round the foe | built, over 012's own effects, which all stay |
| Tifa | Dolphin Blow (action 2576, the follow-up of 2575) | the same | a red flash at her fist, NT's strands of water round the pillar | built, over 012's own effects, which all stay |

## What cannot be taken over
- How NT's pieces move: NT keeps that in a program. Times and ways are made by hand to 012's lengths.
- Bent air (pictures that are normal maps): 012 has nothing like it.
- Films of flames in full: 16 of their pictures are kept.

## Rules for a piece that plays until it is stopped (projectiles, traps)
012 marks such an effect (`a` bit 2) and loops a few ticks of each piece (`Piece.hold`). Length, mark and end of the effect are 012's and are checked by `only_drawn`: a projectile lives as long as
its effect.
