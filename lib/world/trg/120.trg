#12000
Near Death Trap Lions - 12017~
2 bg 100
~
* It takes nine tenths of what the player has left, in the practice yard.
wait 2 sec
%echo% The lions get up, one by one, and stretch.  It's nothing personal.
wait 3 sec
set target %self.people%
while %target%
  set next %target.next_in_room%
  if %target.is_pc%
    if %target.level% < 31
      set hurt %target.hitp%
      eval hurt %hurt% * 9 / 10
      %send% %target% Twelve lions have a go, one after the other. Then the big one yawns, and picks you up by the collar, and THROWS YOU BACK.
      %teleport% %target% 12009
      %force% %target% look
      if %hurt% > 0
        %damage% %target% %hurt%
      end
    end
  else
    %teleport% %target% 12009
  end
  set target %next%
done
~
#12001
Magic User - 12009, 20, 25, 30-32~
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
#12002
Cityguard - 12018, 21~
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
#12015
Room Zone Number~
2 bg 100
~
set room %room.vnum%
eval number %room.strlen%
switch %number%
  case 3
    set zone %room.charat(1)%
  break
  case 4
    set 1st %room.charat(1)%
    set 2nd %room.charat(2)%
    set zone %1st%%2nd%
  break
  case 5
    set 1st %room.charat(1)%
    set 2nd %room.charat(2)%
    set 3rd %room.charat(3)%
    set zone %1st%%2nd%%3rd%
  break
done
%echo% Room #%room.vnum% is part of zone: %zone%
~
#12016
Coliseum judges' small talk~
0 b 1
~
switch %random.3%
  case 1
    say Ten.
  break
  case 2
    emote yawns, and holds up a card without looking.
  break
  case 3
    say Wait for it. Wait for it. ...There. On his bottom.
  break
done
~
#12017
Roman spectator's small talk~
0 b 1
~
switch %random.3%
  case 1
    say OOOH! ...Sorry. That's the next one.
  break
  case 2
    say COME ON, THE LIONS!
  break
  case 3
    emote joins in with something that nobody's said yet.
  break
done
~
#12018
Roman nobleman's small talk~
0 b 2
~
switch %random.2%
  case 1
    say I've always been a great friend of Caesar's. Is anybody writing this down?
  break
  case 2
    emote feels up one sleeve, and then the other.
  break
done
~
#12019
Roman slave's small talk~
0 b 2
~
switch %random.3%
  case 1
    say Four at the gate. Two asleep.
  break
  case 2
    emote greases a boot, and puts it back behind the broom.
  break
  case 3
    say It's got to come SOMETIME.
  break
done
~
#12020
Roman gladiator's small talk~
0 b 2
~
switch %random.2%
  case 1
    say We who are about to die... ow. We who are about to... oh, never mind.
  break
  case 2
    emote falls over, a bit too soon, and gets up again.
  break
done
~
#12021
Chariot driver's small talk~
0 b 2
~
switch %random.1%
  case 1
    say It's the LEFT wheel. It's always the left wheel.
  break
done
~
#12022
Roman coach's small talk~
0 b 2
~
switch %random.1%
  case 1
    say HIT him! What did we SAY? We said, HIT him!
  break
done
~
#12023
Roman healer's small talk~
0 b 2
~
switch %random.2%
  case 1
    emote listens to his own chest, and nods.
  break
  case 2
    say Does it hurt anywhere? Not even a LITTLE?
  break
done
~
#12024
Roman herbalist's small talk~
0 b 2
~
switch %random.1%
  case 1
    emote sniffs a brown leaf, and puts it away as if it were gold.
  break
done
~
#12025
Roman shopkeepers' small talk~
0 b 1
~
switch %random.2%
  case 1
    emote ties a very small bow.
  break
  case 2
    say I don't ask. It's better if you don't ask.
  break
done
~
#12026
Roman peddler's small talk~
0 b 1
~
switch %random.1%
  case 1
    say Apples! Oranges! Same as before!
  break
done
~
#12027
Roman page's small talk~
0 b 1
~
switch %random.1%
  case 1
    say It's URGENT. It's about TOMORROW.
  break
done
~
#12028
Plaintiff's small talk~
0 b 2
~
switch %random.2%
  case 1
    say It was a new ROLL, Your Honor!
  break
  case 2
    emote is absolutely pitiful.
  break
done
~
#12029
Roman vendors' small talk~
0 b 1
~
switch %random.2%
  case 1
    say Get it while it's hot! It's always hot.
  break
  case 2
    say Next! ...You've BEEN next.
  break
done
~
#12030
Roman citizen's small talk~
0 b 1
~
switch %random.3%
  case 1
    say Hello! Lovely day!
  break
  case 2
    say Shall we see you tomorrow?
  break
  case 3
    emote starts to say something new, and can't think of it.
  break
done
~
#12031
Roman soldier's small talk~
0 b 2
~
switch %random.1%
  case 1
    say I've seen the museum. Have YOU seen the museum? It's got a pot in it.
  break
done
~
#12032
Caesar's small talk~
0 b 3
~
switch %random.4%
  case 1
    say Is that the door? No. No, it's the clock.
  break
  case 2
    say We are quite safe. We are as constant as the northern star. Has THAT stopped, too?
  break
  case 3
    emote looks at the golden stand, and at the door, and at the stand.
  break
  case 4
    say I'd like to have seen how the drains came out.
  break
done
~
#12033
Roman judge's small talk~
0 b 2
~
switch %random.1%
  case 1
    say I find for the defendant. I FIND for the... Yes. That's very good.
  break
done
~
#12034
Master scheduler's small talk~
0 b 2
~
switch %random.2%
  case 1
    emote licks a pencil, and turns over a page that isn't there.
  break
  case 2
    say How's the fourteenth for you?
  break
done
~
#12035
Aqueduct slimeball's small talk~
0 b 2
~
switch %random.1%
  case 1
    emote goes 'bloop'.
  break
done
~
#12036
Froboz's small talk~
0 b 2
~
switch %random.2%
  case 1
    say Stand back! ...Farther than that!
  break
  case 2
    emote pats out a small fire on his sleeve.
  break
done
~
#12037
Titus Andronicus's small talk~
0 b 2
~
switch %random.2%
  case 1
    say Forty small knives. What's anybody want with forty small knives?
  break
  case 2
    emote swings a sword at a fly, and there are two flies.
  break
done
~
#12038
Roman senator's small talk~
0 b 2
~
switch %random.2%
  case 1
    emote touches something under his arm, and jumps when you look.
  break
  case 2
    say It's for the cheese.
  break
done
~
#12039
Roman court's small talk~
0 b 2
~
switch %random.2%
  case 1
    say Shhh.
  break
  case 2
    emote looks at the judge, and the judge looks at the window.
  break
done
~
#12040
Jupiter's small talk~
0 b 3
~
switch %random.2%
  case 1
    say I could've stopped it, you know. The thing with the knives. I'd thought that it was his to have.
  break
  case 2
    emote rumbles, a long way off.
  break
done
~
#12041
Venus's small talk~
0 b 2
~
switch %random.2%
  case 1
    emote drops a petal, and watches where it goes.
  break
  case 2
    say It's the end that makes them look up.
  break
done
~
#12042
Mars's small talk~
0 b 2
~
switch %random.2%
  case 1
    say The EIGHTEENTH! I'd had the elephants booked!
  break
  case 2
    emote stamps on a puddle. It's got a second wind, and splashes him.
  break
done
~
#12043
Mercury's small talk~
0 b 2
~
switch %random.2%
  case 1
    say Past Ghenna, it says. Have you ever BEEN past Ghenna? I ran out of map.
  break
  case 2
    emote holds an envelope up to the sun, and sighs.
  break
done
~
#12044
Executioner's small talk~
0 b 2
~
switch %random.2%
  case 1
    emote turns a slice of toast over.
  break
  case 2
    say I've got a bit of a cough coming, I think. For tomorrow.
  break
done
~
#12045
Baker and grocer's small talk~
0 b 1
~
switch %random.2%
  case 1
    emote wipes the counter, and it was clean.
  break
  case 2
    say It's coming in the morning.
  break
done
~
$~
