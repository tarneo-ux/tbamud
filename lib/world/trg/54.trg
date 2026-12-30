#5400
Thief Guildguard - 5459~
0 q 100
~
* Check the direction the player must go to enter the guild.
if %direction% == south
  * Stop them if they are not the appropriate class.
  if %actor.class% != thief
    return 0
    %send% %actor% The guard humiliates you, and blocks your way.
    %echoaround% %actor% The guard humiliates %actor.name%, and blocks %actor.hisher% way.
  end
end
~
#5401
Mage Guildguard - 5456~
0 q 100
~
* Check the direction the player must go to enter the guild.
if %direction% == north
  * Stop them if they are not the appropriate class.
  if %actor.class% != magic user
    return 0
    %send% %actor% The guard humiliates you, and blocks your way.
    %echoaround% %actor% The guard humiliates %actor.name%, and blocks %actor.hisher% way.
  end
end
~
#5402
Cleric Guildguard - 5457~
0 q 100
~
* Check the direction the player must go to enter the guild.
if %direction% == south
  * Stop them if they are not the appropriate class.
  if %actor.class% != cleric
    return 0
    %send% %actor% The guard humiliates you, and blocks your way.
    %echoaround% %actor% The guard humiliates %actor.name%, and blocks %actor.hisher% way.
  end
end
~
#5403
Warrior Guildguard - 5458~
0 q 100
~
* Check the direction the player must go to enter the guild.
if %direction% == south
  * Stop them if they are not the appropriate class.
  if %actor.class% != warrior
    return 0
    %send% %actor% The guard humiliates you, and blocks your way.
    %echoaround% %actor% The guard humiliates %actor.name%, and blocks %actor.hisher% way.
  end
end
~
#5404
Magic User - 5421-5428, 5440, 5455~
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
#5405
Cityguard - 5434, 61-63, 82~
0 b 50
~
if !%self.fighting%
  set actor %random.char%
  if %actor%
    if %actor.is_killer%
      emote screams 'HEY!!!  You're one of those PLAYER KILLERS!!!!!!'
      kill %actor.name%
    elseif %actor.is_thief%
      emote screams 'HEY!!!  You're one of those PLAYER THIEVES!!!!!!'
      kill %actor.name%
    elseif %actor.cha% < 6
      %send% %actor% %self.name% spits in your face.
      %echoaround% %actor% %self.name% spits in %actor.name%'s face.
    end
    if %actor.fighting%
      eval victim %actor.fighting%
      if %actor.align% < %victim.align% && %victim.align% >= 0
        emote screams 'PROTECT THE INNOCENT!  BANZAI!  CHARGE!  ARARARAGGGHH!'
        kill %actor.name%
      end
    end
  end
end
~
#5406
Healer - 5481~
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
#5407
Thief - 5435~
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
#5408
Beggar's small talk~
0 b 1
~
switch %random.4%
  case 1
    say Spare a coin? An old one, if you've got it.
  break
  case 2
    say I had a house with a blue door. Not here.
  break
  case 3
    emote looks up at the flags, and down at the bowl.
  break
  case 4
    say They were very nice about it. 'Next week,' they said.
  break
done
~
#5409
Baker's small talk~
0 b 3
~
switch %random.3%
  case 1
    say It's fresh! Of course it's fresh. It can't help it.
  break
  case 2
    emote puts a red queen on a black king, and wins, and shuffles.
  break
  case 3
    say I'd give my rolling pin for one burned loaf.
  break
done
~
#5410
Foreman's small talk~
0 b 3
~
switch %random.3%
  case 1
    shout MORE STONES! No, SMALLER ones! No, BIGGER!
  break
  case 2
    emote looks at his watch, and at the pothole, and at his watch.
  break
  case 3
    say It was flat a minute ago! You all saw it! It was FLAT!
  break
done
~
#5411
Tourist's small talk~
0 b 1
~
switch %random.3%
  case 1
    say Excuse me, which way is the Temple of Midgaard?
  break
  case 2
    emote points the strange object at you, and it goes click.
  break
  case 3
    say Is it always this lively? Everyone's so HAPPY!
  break
done
~
#5412
Librarian's small talk~
0 b 3
~
switch %random.3%
  case 1
    emote straightens the cloth on the shelf at the back.
  break
  case 2
    say If you are going into the desert, tell me what is left. Quietly.
  break
  case 3
    say The books here are all very new. They'd like to meet an old one.
  break
done
~
#5413
Chess players' small talk~
0 b 1
~
switch %random.3%
  case 1
    say Your move. It's been your move for a while.
  break
  case 2
    emote reaches for a knight, and thinks better of it.
  break
  case 3
    say At the Lion Gate we used to play for figs.
  break
done
~
#5414
Prophet's small talk~
0 b 1
~
switch %random.3%
  case 1
    say THE END IS NEAR! It is. I think. It was the last time.
  break
  case 2
    say REPENT! Or have a fig. I don't know any more.
  break
  case 3
    emote looks at the bright white lamps on the palace, and goes quiet.
  break
done
~
#5415
Brother John's small talk~
0 b 3
~
switch %random.3%
  case 1
    say Thank you, New Thalos! This one's our last song!
  break
  case 2
    emote sings, and a moment later his mouth moves.
  break
  case 3
    say One more? All right! ONE more!
  break
done
~
#5416
Old mage's small talk~
0 b 3
~
switch %random.3%
  case 1
    emote pours five drinks with nobody's hands.
  break
  case 2
    say What'll it be? It'll be the same as last night. It's all right.
  break
  case 3
    say I knew a spell, once, for putting things out.
  break
done
~
#5417
Tailor's small talk~
0 b 3
~
switch %random.3%
  case 1
    say Those boots. Who did that to you?
  break
  case 2
    emote measures you from across the room, and sighs.
  break
  case 3
    say In this light it will never fade. Nothing does.
  break
done
~
#5418
Vera's small talk~
0 b 3
~
switch %random.3%
  case 1
    say Are you eating? You aren't eating. Look at you.
  break
  case 2
    say Take a fig. Go on. They'll be just as good tomorrow.
  break
  case 3
    emote puts six plates in a row, and takes four of them away.
  break
done
~
#5419
Butcher's small talk~
0 b 3
~
switch %random.3%
  case 1
    emote throws his cleaver up in the air. Everybody steps back.
  break
  case 2
    shout NEXT!
  break
  case 3
    say Still fresh! Look! It's looking at you!
  break
done
~
#5420
Dockworker's small talk~
0 b 1
~
switch %random.3%
  case 1
    say Mind your back.
  break
  case 2
    emote carries a crate past you, and then carries it back again.
  break
  case 3
    say In goes out, out goes in. Don't ask me.
  break
done
~
#5421
Kid's small talk~
0 b 1
~
switch %random.3%
  case 1
    say Mister! Your bag's open! No? It is now.
  break
  case 2
    emote counts coins into nine heaps, and looks at two of them.
  break
  case 3
    say We've got a way in that the guards don't know. Not telling.
  break
done
~
#5422
Priest's small talk~
0 b 3
~
switch %random.3%
  case 1
    say Has anybody got a cough? Anybody? A splinter?
  break
  case 2
    emote looks at his list of prayers, and adds a dot.
  break
  case 3
    say Nobody has asked me about the ones who stayed behind. Not once.
  break
done
~
#5423
Shipwright's small talk~
0 b 3
~
switch %random.3%
  case 1
    say A boat's for getting away in. They forget that, here.
  break
  case 2
    emote carves a bit off a stick, and it's a smaller boat.
  break
  case 3
    say That river comes past an island. There's a maze on it. Don't.
  break
done
~
#5424
Mender of armor's small talk~
0 b 3
~
switch %random.2%
  case 1
    say Thicker. I make them thicker now.
  break
  case 2
    emote knocks on a breastplate, and listens.
  break
done
~
#5425
Witch's small talk~
0 b 3
~
switch %random.2%
  case 1
    emote stirs seven times to the left, and winks at the pot.
  break
  case 2
    say I sold a man a potion for getting over it. He brought it back.
  break
done
~
#5426
Braheem's small talk~
0 b 3
~
switch %random.3%
  case 1
    say Don't look at me like that. Not you. The wall.
  break
  case 2
    say I asked for a dozen lamps from the High Tower. They sent a LETTER.
  break
  case 3
    emote puts an ear to the bricks. 'It says that it's tired,' he says.
  break
done
~
#5427
Patch's small talk~
0 b 3
~
switch %random.3%
  case 1
    say Shut the door. It's bright out there.
  break
  case 2
    say I lost it to a parrot. The eye, I mean.
  break
  case 3
    emote wipes the old counter, very carefully, around the burn marks.
  break
done
~
#5428
Leather dude's small talk~
0 b 3
~
switch %random.2%
  case 1
    emote creaks.
  break
  case 2
    say It's you. It's SO you. I can hardly see the cow.
  break
done
~
#5429
Mayor's small talk~
0 b 3
~
switch %random.3%
  case 1
    emote thumps his foot on a form. APPROVED.
  break
  case 2
    emote eats a form. DENIED.
  break
  case 3
    emote looks at the empty hook on the wall, and his ears go down.
  break
done
~
#5430
Merchant's small talk~
0 b 1
~
switch %random.3%
  case 1
    say I'll buy your old coins. Two new ones for each. Three!
  break
  case 2
    say I sold a red gentleman a purse. He filled it here. Never haggled.
  break
  case 3
    emote shakes the sand out of his sleeve, and the sweepers glare.
  break
done
~
#5431
Party's small talk~
0 b 3
~
switch %random.2%
  case 1
    say Has anyone seen our healer?
  break
  case 2
    say We need one more. Then we're off. Any day now.
  break
done
~
#5432
Druid's small talk~
0 b 3
~
switch %random.2%
  case 1
    say It isn't kind. You've got to let them drop.
  break
  case 2
    emote picks a leaf out of his hair, and it's a new one.
  break
done
~
#5433
Shopkeeper's small talk~
0 b 3
~
switch %random.2%
  case 1
    say Going somewhere? Why?
  break
  case 2
    emote checks the straps of a big backpack, under the counter.
  break
done
~
#5434
Sultan's small talk~
0 b 3
~
switch %random.3%
  case 1
    say Welcome! Isn't it wonderful? Isn't everything wonderful?
  break
  case 2
    emote looks at the door, and at the empty chair, and smiles.
  break
  case 3
    say Have some cake! We have so MUCH cake.
  break
done
~
#5435
Nichole's small talk~
0 b 3
~
switch %random.3%
  case 1
    say And one, and two, and TURN! Again!
  break
  case 2
    emote feels for something under the third pillow.
  break
  case 3
    say We used to stamp harder than this. Before. Never mind. AGAIN!
  break
done
~
#5436
Jailer's small talk~
0 b 3
~
switch %random.2%
  case 1
    %echo% The jailer snores.
  break
  case 2
    %echo% The jailer mumbles in his sleep, 'It had a name. It HAD a name.'
  break
done
~
#5437
Gardener's small talk~
0 b 3
~
switch %random.2%
  case 1
    say Nothing ever wilts. Do you know how BORING that is?
  break
  case 2
    emote plants a dandelion, very gently, and then pulls it up.
  break
done
~
#5438
Chef's small talk~
0 b 3
~
switch %random.2%
  case 1
    say They'll be here any minute! Don't touch that!
  break
  case 2
    emote tastes the soup, and tastes it again, and writes down 'yes'.
  break
done
~
#5439
Keeper's small talk~
0 b 3
~
switch %random.3%
  case 1
    say You may say a name, if you've got one.
  break
  case 2
    say The city in the desert is still burning. They all know it.
  break
  case 3
    emote pours a little water into the basin, and it makes hardly any sound.
  break
done
~
#5440
Couatl's small talk~
0 b 3
~
switch %random.2%
  case 1
    say Ask me about the gate. Nobody ever asks me about the gate.
  break
  case 2
    emote folds its wings, and looks at the door.
  break
done
~
#5441
Mimic's small talk~
0 b 3
~
switch %random.2%
  case 1
    emote blinks.
  break
  case 2
    say Are you eating enough? Stand up straight.
  break
done
~
#5442
Wolverine's small talk~
0 b 3
~
switch %random.2%
  case 1
    emote scrapes the glove along a pipe. There isn't a pipe.
  break
  case 2
    say One, two. You know the rest.
  break
done
~
$~
