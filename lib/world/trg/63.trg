#6300
Mahatma takes your gold - 6318~
0 g 100
~
* By Rumble of The Builder Academy    tbamud.com 9091
* Mahatma takes the gold that players carry and nine tenths of their health.
* He leaves their items alone. The way out is west.
wait 2 sec
say Welcome, welcome! Mind the step. There isn't one.
wait 2 sec
set room %self.room%
set target %room.people%
while %target%
  set next %target.next_in_room%
  if %target.is_pc% && %target.level% < 31
    set coins %target.gold%
    set hurt %target.hitp%
    eval hurt %hurt% * 9 / 10
    if %coins% > 0
      %send% %target% Mahatma bows, trips you, and bows again. Your purse is empty.
      eval taken %target.gold(-%coins%)%
      eval kept %self.gold(%coins%)%
    else
      %send% %target% Mahatma looks into your purse, and trips you, out of pity.
    end
    if %hurt% > 0
      %damage% %target% %hurt%
    end
    %send% %target% There is a gap in the wall to the WEST. You could crawl out through it.
  end
  set target %next%
done
~
#6301
Magic User - 6302, 6309, 6312, 6314, 6315~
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
#6302
Ashmantle's small talk~
0 b 3
~
switch %random.3%
  case 1
    say Nine days! Nobody has ever been king like that for nine days.
  break
  case 2
    emote pulls the purple cloak closer, and listens to it, and sniffs.
  break
  case 3
    say On Day Six I gave them a parade. They were ever so quiet.
  break
done
~
#6303
Orc's small talk~
0 b 3
~
switch %random.3%
  case 1
    say Is she cross? Did she say if she was cross?
  break
  case 2
    emote pulls at the web with one arm. It gives a bit, and takes it back.
  break
  case 3
    say I got a KEY to deliver. It's URGENT. What year is it?
  break
done
~
#6304
Winder's small talk~
0 b 3
~
switch %random.3%
  case 1
    say Was that the end? No. No, it was a knot.
  break
  case 2
    emote wipes a hand on the thread, and the thread on a hand.
  break
  case 3
    say Tell my sister that I'll be home as soon as I've finished this one.
  break
done
~
#6305
Imp's small talk~
0 b 3
~
switch %random.2%
  case 1
    say Pick a hand! Ha! Wrong. They're both wrong.
  break
  case 2
    emote vanishes, and comes back with your hat, and it isn't your hat.
  break
done
~
#6306
Hermit's small talk~
0 b 3
~
switch %random.3%
  case 1
    say Go back! No? Well, wipe your feet.
  break
  case 2
    say Every web has a loose end. She knows it, too. Watch her eyes when you say SCISSORS.
  break
  case 3
    emote lights a new candle from the old one, and watches the old one go out.
  break
done
~
#6307
Donjonkeeper's small talk~
0 b 3
~
switch %random.3%
  case 1
    say Number four? Is number four here? No, sit down, sir, I am only asking.
  break
  case 2
    emote tries the green door with his shoulder. It doesn't move.
  break
  case 3
    say It is a very nice garden. I looked through the keyhole, once.
  break
done
~
#6308
Arachnos's small talk~
0 b 3
~
switch %random.3%
  case 1
    say It isn't finished. I could finish it whenever I liked. Do sit down.
  break
  case 2
    emote pulls a thread straight, and somewhere far off a ship's bell rings.
  break
  case 3
    say My friends sent me a lamp, so that I need never stop. Wasn't that kind?
  break
done
~
#6309
Ki-Rin's small talk~
0 b 3
~
switch %random.3%
  case 1
    say Nine thousand, four hundred and five... and you. Hello.
  break
  case 2
    say If I let go they would fall. So I don't let go. It is quite simple.
  break
  case 3
    emote shifts her weight, very carefully, and the whole web sighs.
  break
done
~
$~
