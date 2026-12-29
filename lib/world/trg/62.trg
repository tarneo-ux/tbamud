#6200
Orc hunter's small talk~
0 b 3
~
switch %random.4%
  case 1
    say You from outside? Is it still autumn out there?
  break
  case 2
    say Shh. You scare dinner.
  break
  case 3
    emote steps over a snare, and looks proud.
  break
  case 4
    say Not go with the tall one. Nobody who goes with the tall one gets better.
  break
done
~
#6201
Orc chief's small talk~
0 b 3
~
switch %random.4%
  case 1
    say I sent him all our money. He sent it back, with a receipt.
  break
  case 2
    say We dug the graves. They are good graves. Nobody can use them.
  break
  case 3
    emote straightens his crown of leaves.
  break
  case 4
    say The goblins went up to the forest. They said to come too. They forgot about the wall.
  break
done
~
#6202
Orc woman's small talk~
0 b 3
~
switch %random.3%
  case 1
    say Please. We haven't anything.
  break
  case 2
    emote tucks a blanket around somebody who doesn't wake up.
  break
  case 3
    say Do you know any songs? The old ones have stopped working.
  break
done
~
#6203
Orc child's small talk~
0 b 3
~
switch %random.3%
  case 1
    say Do you want to see my stones?
  break
  case 2
    say Is it true that there is snow, on the other side?
  break
  case 3
    emote hides behind you. It takes her a moment to see her mistake.
  break
done
~
#6204
Waiting mother's small talk~
0 b 3
~
switch %random.3%
  case 1
    say Any day now. That's what I say every day.
  break
  case 2
    emote sings very softly to her round belly.
  break
  case 3
    say If the light goes out, will you come and tell me?
  break
done
~
#6205
Mutant orc's small talk~
0 b 3
~
switch %random.3%
  case 1
    say And then we go down to the river, and, and, and...
  break
  case 2
    emote laughs at a joke that nobody told.
  break
  case 3
    emote stares at the lamp until its eyes water.
  break
done
~
#6206
Elstar's small talk~
0 b 3
~
switch %random.4%
  case 1
    say Every doctor is hated until the cure is found.
  break
  case 2
    say Please don't touch the lamps. They have been counted.
  break
  case 3
    emote makes a small, neat note in a small, neat book.
  break
  case 4
    say The orcs would only have died anyway. That is rather the point.
  break
done
~
#6207
Elven child's small talk~
0 b 3
~
switch %random.4%
  case 1
    say Master says that they're all getting better. He says it takes time.
  break
  case 2
    emote folds a paper boat and sets it on the water.
  break
  case 3
    say I'm not allowed in the big room. I'm only on mice.
  break
  case 4
    say If you're going to the cave, would you ask them how the soup was?
  break
done
~
#6208
Elven child gives the key - 6211~
0 g 100
~
* A player who has seen the sickroom (6254) gets the laboratory key (6200).
if !%actor.is_pc%
  halt
end
if !%actor.varexists(saw_orc_sickroom)% || %actor.has_item(6200)%
  halt
end
rdelete saw_orc_sickroom %actor.id%
wait 1 sec
if %actor.room% != %self.room%
  set saw_orc_sickroom 1
  remote saw_orc_sickroom %actor.id%
  halt
end
say You've been to see the patients! Are they any better?
wait 3 sec
if %actor.room% != %self.room%
  set saw_orc_sickroom 1
  remote saw_orc_sickroom %actor.id%
  halt
end
emote looks at your face for a while, and stops smiling.
wait 3 sec
if %actor.room% != %self.room%
  set saw_orc_sickroom 1
  remote saw_orc_sickroom %actor.id%
  halt
end
say He told me that it was medicine.
%load% obj 6200 %actor% inv
%send% %actor% The elven child takes a key from around his neck and puts it in your hand.
%echoaround% %actor% The elven child takes a key from around his neck and gives it to %actor.name%.
~
#6209
Orc sickroom is seen - 6254~
2 g 100
~
* Remembered by the elven child (6211), who gives the key to the laboratory.
if %actor.is_pc%
  set saw_orc_sickroom 1
  remote saw_orc_sickroom %actor.id%
end
~
$~
