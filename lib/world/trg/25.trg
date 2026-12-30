#2500
Near Death Trap Whirlpool - 2529~
2 bg 100
~
* It takes nine tenths of what the player has left, and washes them up.
wait 4 sec
%echo% You go around, and around, and you're out of breath.
wait 3 sec
%echo% Something lets go of your ankles.  The pool doesn't like the taste of you.
wait 1 sec
set target %self.people%
while %target%
  set next %target.next_in_room%
  if %target.is_pc%
    if %target.level% < 31
      set hurt %target.hitp%
      eval hurt %hurt% * 9 / 10
      %send% %target% You're washed up at the edge of the pool, more dead than alive.
      %teleport% %target% 2525
      %force% %target% look
      if %hurt% > 0
        %damage% %target% %hurt%
      end
    end
  else
    %teleport% %target% 2525
  end
  set target %next%
done
~
#2501
Magic User - 4,7,8,10,14-18,20-34,36-38,40-41,48-49,52-54,56-57,59-60,62,64~
0 k 10
~
switch %actor.level%
  case 1
  case 2
  case 3
  break
  case 4
    dg_cast 'magic missile' %actor%
  break
  case 5
    dg_cast 'chill touch' %actor%
  break
  case 6
    dg_cast 'burning hands' %actor%
  break
  case 7
  case 8
    dg_cast 'shocking grasp' %actor%
  break
  case 9
  case 10
  case 11
    dg_cast 'lightning bolt' %actor%
  break
  case 12
    dg_cast 'color spray' %actor%
  break
  case 13
    dg_cast 'energy drain' %actor%
  break
  case 14
    dg_cast 'curse' %actor%
  break
  case 15
    dg_cast 'poison' %actor%
  break
  case 16
    if %actor.align% > 0
      dg_cast 'dispel good' %actor%
    else
      dg_cast 'dispel evil' %actor%
    end
 break
  case 17
  case 18
    dg_cast 'call lightning' %actor%
  break
  case 19
  case 20
  case 21
  case 22
    dg_cast 'harm' %actor%
  break
  default
    dg_cast 'fireball' %actor%
  break
done
~
#2502
Thief - 2511~
0 b 10
~
set actor %random.char%
if %actor%
  if %actor.is_pc% && %actor.gold%
    %send% %actor% You discover that %self.name% has %self.hisher% hands in your wallet.
    %echoaround% %actor% %self.name% tries to steal gold from %actor.name%.
    eval coins %actor.gold% * %random.10% / 100
    nop %actor.gold(-%coins%)%
    nop %self.gold(%coins%)%
  end
end
~
#2503
Healer - 2501~
0 b 10
~
* This is required because a random trig does not have an actor.
set actor %random.char%
* only continue if an actor is defined.
if %actor%
  * if they have lost more than half their hitpoints heal em
  if %actor.hitp% < %actor.maxhitp% / 2
    wait 1 sec
    say You are injured, let me help.
    wait 2 sec
    %echoaround% %actor% %self.name% lays %self.hisher% hands on %actor.name%'s wounds and bows %actor.hisher% head in concentration.
    %send% %actor% %self.name% lays %self.hisher% hands on your wounds and bows %actor.hisher% head in concentration.
    dg_cast 'heal' %actor%
  end
end
~
#2504
Energy field lets you out again - 2592~
2 bg 100
~
wait 6 sec
%echo% A voice says, 'Is that one of mine?  It hasn't got any HORNS.'
wait 5 sec
%echo% The field crackles, and spits you out.
wait 1 sec
set target %self.people%
while %target%
  set next %target.next_in_room%
  if %target.is_pc%
    if %target.level% < 31
      %teleport% %target% 2590
      %force% %target% look
    end
  else
    %teleport% %target% 2590
  end
  set target %next%
done
~
#2505
Lost adventurer's small talk~
0 b 2
~
switch %random.2%
  case 1
    say I've tried north. I've tried all FOUR of the norths.
  break
  case 2
    emote draws a small cross on a map, and looks around, and rubs it out.
  break
done
~
#2506
Edgar's small talk~
0 b 4
~
switch %random.3%
  case 1
    say Pardon me, can you tell me where to buy cups?
  break
  case 2
    say They said it was next to the bakery. Is this next to the bakery?
  break
  case 3
    emote bows to a shadow, and asks it about cups.
  break
done
~
#2507
Parcel mage's small talk~
0 b 1
~
switch %random.3%
  case 1
    say Mind your back! Parcel!
  break
  case 2
    say It's two hundred and thirteen, with this one.
  break
  case 3
    emote shakes a parcel, and listens to it, and remembers that he isn't supposed to.
  break
done
~
#2508
Strick's small talk~
0 b 2
~
switch %random.2%
  case 1
    emote looks at a glass, and it fills itself, and flies off.
  break
  case 2
    say If a lamp burns for ever, then somebody's paying for it. That's all I'll say. I run a BAR.
  break
done
~
#2509
Tatorious's small talk~
0 b 2
~
switch %random.2%
  case 1
    say For you? Half price! Half of WHAT is a very good question.
  break
  case 2
    emote winks at you, and something in your purse goes 'clink'.
  break
done
~
#2510
Ezmerelda's small talk~
0 b 2
~
switch %random.2%
  case 1
    say Eat! You're all bones! I can SEE them, dear, it's a spell.
  break
  case 2
    emote stirs the pot, and the pot stirs back.
  break
done
~
#2511
Cook's helper's small talk~
0 b 2
~
switch %random.2%
  case 1
    emote puts a second piece of bread on a tray, and looks to see if anyone has noticed.
  break
  case 2
    say I only take the soup down. I don't READ anything.
  break
done
~
#2512
Prisoner's signs~
0 b 4
~
switch %random.3%
  case 1
    emote points at you, and then at the wall, and then holds up his fingers. How many?
  break
  case 2
    emote tears off a slip of paper, and writes on it, and hides it in the straw.
  break
  case 3
    emote draws a lamp in the dust, and puts his hand over it, and shakes his head.
  break
done
~
#2513
Jailor's small talk~
0 b 2
~
switch %random.2%
  case 1
    %echo% The Jailor mumbles, 'I haven't opened ANY of them', and turns over.
  break
  case 2
    %echo% The Jailor snores, and stops, and looks at the mail bag with one eye.
  break
done
~
#2514
Kitten's small talk~
0 b 3
~
switch %random.2%
  case 1
    emote says 'mew', as loudly as it can, and it isn't very loud.
  break
  case 2
    emote looks at your hood, and then at the door, and then at your hood.
  break
done
~
#2515
Bored student's small talk~
0 b 1
~
switch %random.2%
  case 1
    emote yawns, and so does everybody else.
  break
  case 2
    emote draws a very small magic missile in the margin. It goes off.
  break
done
~
#2516
The talk about the light~
0 b 5
~
switch %random.3%
  case 1
    say And so, my friends, we found a light that cannot go out! Yes. Thank you.
  break
  case 2
    say And you'll be asking, WHERE does it come from? Well. Excuse me. My water.
  break
  case 3
    emote drinks some water, for quite a long time, and turns over two pages at once.
  break
done
~
#2517
Battle mistress's small talk~
0 b 2
~
switch %random.2%
  case 1
    say AGAIN! And look where it's GOING, this time!
  break
  case 2
    say Everybody goes down in the end. It isn't the going down that's wrong. It's nobody CATCHING you.
  break
done
~
#2518
Tired teacher's small talk~
0 b 2
~
switch %random.2%
  case 1
    say He only asked them to read the letters. That's all that he did.
  break
  case 2
    emote stirs a second cup of coffee, and puts it in front of the empty chair.
  break
done
~
#2519
Label scribe's small talk~
0 b 2
~
switch %random.2%
  case 1
    emote writes 'With the compliments of', and flexes her hand, and writes it again.
  break
  case 2
    say Four hundred and one. Do you know, I had a book to finish.
  break
done
~
#2520
Master Scribe's small talk~
0 b 2
~
switch %random.2%
  case 1
    say WHO invites two hundred and thirty people, and forgets to say WHEN?
  break
  case 2
    emote crosses something out, and moans about the price of candles.
  break
done
~
#2521
Enchanter's small talk~
0 b 2
~
switch %random.2%
  case 1
    say A FOOT! Forty years at the forge, and they want a FOOT!
  break
  case 2
    emote whispers to a sword, and it blushes.
  break
done
~
#2522
Alchemist's small talk~
0 b 2
~
switch %random.2%
  case 1
    say It's got to be CLEAR! So clear that the GHERKINS don't know!
  break
  case 2
    emote drinks something, and looks at the bottle, and says, 'Oh. The blue one.'
  break
done
~
#2523
Summoner's small talk~
0 b 4
~
switch %random.2%
  case 1
    say Not yet. Not yet. NOT yet. ...There. That's enough. That's ENOUGH.
  break
  case 2
    say I only OPEN it. I don't pull. I've told them that, and they just write it down.
  break
done
~
#2524
Charmer's small talk~
0 b 2
~
switch %random.2%
  case 1
    say You'd like to give me your boots. No? You WOULD, you know.
  break
  case 2
    emote smiles, and you find that you're smiling, too, and stop it.
  break
done
~
#2525
Spellbinder's small talk~
0 b 2
~
switch %random.2%
  case 1
    say HOLD STILL! ...No, it does. That's what I don't like about it.
  break
  case 2
    emote ties a knot in nothing, and gives it a pull, and nods.
  break
done
~
#2526
Golem Maker's small talk~
0 b 2
~
switch %random.2%
  case 1
    say There. Now you've got a nice face. Mind the stairs.
  break
  case 2
    emote looks at a gap in a row of golems, and blows his nose.
  break
done
~
#2527
Cloth golem's small talk~
0 b 2
~
switch %random.2%
  case 1
    emote falls over, and gets up as something else.
  break
  case 2
    emote holds its pocket open, and a mouse gets out, and says thank you.
  break
done
~
#2528
Illusionist's small talk~
0 b 2
~
switch %random.2%
  case 1
    say GRR! ...Too much? I can do a goose.
  break
  case 2
    emote turns blue, and then into a hat stand, and then into an old man in a nightshirt.
  break
done
~
#2529
Necromancer's small talk~
0 b 2
~
switch %random.2%
  case 1
    say Lie DOWN, can't you! I said the WORDS! I said them TWICE!
  break
  case 2
    emote ties a ribbon around a skeleton's wrist, and waits, and takes it off again.
  break
done
~
#2530
Tired giant's small talk~
0 b 2
~
switch %random.2%
  case 1
    emote lies down on the floor, and closes his eyes, and opens them again, and gets up.
  break
  case 2
    emote yawns, and it goes on for a minute, and doesn't help.
  break
done
~
#2531
Faceless witch's small talk~
0 b 1
~
switch %random.3%
  case 1
    emote giggles, and it goes right down your back.
  break
  case 2
    say That one can't bear to be alone. Write it DOWN, dear.
  break
  case 3
    emote waves at somebody in a mirror. They don't wave back.
  break
done
~
#2532
Librarian's small talk~
0 b 2
~
switch %random.2%
  case 1
    %echo% The Librarian mumbles, 'Nine books. NINE', and turns his cheek over.
  break
  case 2
    %echo% The Librarian stamps something in his sleep. It's his own hand.
  break
done
~
#2533
Gray Master's small talk~
0 b 4
~
switch %random.3%
  case 1
    say A hundred and fourteen. It was a hundred and thirteen this morning.
  break
  case 2
    say I don't think that we FOUND it, you know. I think that we picked it up.
  break
  case 3
    emote moves a pebble from one side to the other, and back.
  break
done
~
#2534
Dark Master's small talk~
0 b 4
~
switch %random.2%
  case 1
    say The WORLD shall kneel! On Monday. I've got a thing on Monday. TUESDAY.
  break
  case 2
    emote laughs a terrible laugh, and somewhere behind him a dog wakes up, and barks.
  break
done
~
#2535
White Master's small talk~
0 b 4
~
switch %random.2%
  case 1
    say Nobody ought to have to lose anybody. What's wrong with that? Tell me what's WRONG with that.
  break
  case 2
    emote straightens a pen that wasn't crooked.
  break
done
~
#2536
Calico cat's small talk~
0 b 2
~
switch %random.2%
  case 1
    emote gets up, and turns around three times, and takes the rest of the cushion.
  break
  case 2
    emote looks at the pale light to the north, and its fur goes up.
  break
done
~
#2537
Grand Mistress's small talk~
0 b 4
~
switch %random.3%
  case 1
    say It was so cold. And it was so WARM. You'd have picked it up, too.
  break
  case 2
    say People ask me how I've stayed so young. Nobody's ever asked me if I've got tired of it.
  break
  case 3
    emote strokes the cat, and looks north, and counts something under her breath.
  break
done
~
$~
