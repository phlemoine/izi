#!/bin/bash
NUM_TC=21
thing_id=`cat test/thing_id`
test_log=/dev/null
test_report=test/test_report.txt
testcase() {
  res=""
  why=""
  while [ "$res" == "" ]
  do 
    echo -n "$1 : [y/n/i/w] " 
    read -N 1 yn; echo
    case $yn in
      [yY]) res="PASSED";;
      [nN]) res="FAILED"; read -p "why? : " why;;
      [iI]) res="inconclusive";;
      [wW]) res="waiting results";;
    esac 
  done
  echo $2 $res $thing_id $why >>$test_report
}

###############################
TC1(){
echo "Say Hello ! (iterate)"
if [ $1 == "run" ]; then
./test/voice.sh $thing_id $2 >>$test_log
testcase "did you hear hllo ? use inconclusive for bad quality audio" TC1
fi
}
TC2(){
echo "check the led cycling thru 3 colors and switching off (iterate)"
if [ $1 == "run" ]; then
./test/cecilia.sh $thing_id $2 >>$test_log
testcase "did you see the led cycling and turning off?" TC2
fi
}
TC3(){
echo "listen..."
if [ $1 == "run" ]; then
./test/download.sh $thing_id play >>$test_log
testcase "did you hear the message ?" TC3
fi
}
TC4(){
echo "check IZI log:downloading files for playback"
if [ $1 == "run" ]; then
./test/load-fs.sh $thing_id >>$test_log
testcase "did all the file downloaded and played properly ?" TC4
fi
}
TC5(){
echo "Downloading a 200kB file"
if [ $1 == "run" ]; then
cp test/socket.files/200k.txt /var/www/html/sampledir/test.txt
python ../../aws/w2.py $thing_id/control test:file >$test_log
testcase "check the log and confirm file downloaded succesfully [search for this log: tskdownload: File test.txt download: success (rc=200597)]" TC5
fi
}
TC6(){
echo "Adding a friend: DELL tablet. No impact on DB"
if [ $1 == "run" ]; then
python ../../aws/w2.py $thing_id/control waldo:addfriend989096fd4ed6K99Z >>$test_log
testcase "check the logs from the server: should show a 'found K'" TC6
fi
}
TC7(){
echo "Changing friend's rssi level so I and r ping pong. No impact on DB"
if [ $1 == "run" ]; then
python ../../aws/w2.py $thing_id/control waldo:setrssir99Z >>$test_log
python ../../aws/w2.py $thing_id/control waldo:setrssiI99Z >>$test_log
testcase "check the logs from waldo: should show a command... and light should go blue and light blue" TC7
fi
}
TC8(){
echo "Init waldo with 5 friends"
if [ $1 == "run" ]; then
python ../../aws/w2.py $thing_id/status hello >>$test_log
testcase "check the logs from waldo: should show a series of command" TC8
fi
}
TC9(){
echo "Reset Waldo"
if [ $1 == "run" ]; then
python ../../aws/w2.py $thing_id/control syst:rstw >>$test_log
testcase "check the logs from waldo: should show a reset" TC9
fi
}
TC10(){
echo "Reset Izi"
if [ $1 == "run" ]; then
python ../../aws/w2.py $thing_id/control syst:rsti >>$test_log
testcase "check the logs from Izi: should show a reset" TC10
fi
}
TC11(){
echo "Format file system"
if [ $1 == "run" ]; then
python ../../aws/w2.py $thing_id/control file:form >>$test_log
testcase "check the logs from Izi: should show something" TC11
fi
}
TC12(){
echo "check the led cycling thru rainbow colors and switching off (iterate)"
if [ $1 == "run" ]; then
./test/rainbow.sh $thing_id $2 >>$test_log
testcase "did you see the led cycling thru rainbow colors and turning off?" TC12
fi
}
TC13(){
echo "force izi to report status"
if [ $1 == "run" ]; then
mysql -u dev izi -e "select thing_id,version,file_system_used,last_seen,now() from izi_device where thing_id='$thing_id';"
python ../../aws/w2.py $thing_id/control rept_fs  >>$test_log
python ../../aws/w2.py $thing_id/control rept_mem >>$test_log
read -p "press enter to run sql query" enter
mysql -u dev izi -e "select thing_id,version,file_system_used,last_seen,now() from izi_device where thing_id='$thing_id';"
testcase "check database to see updated timestamp and FS usage" TC13
fi
}
TC14(){
echo "led color should not randomly change after audio playback (iterate)"
if [ $1 == "run" ]; then
echo "carefully watch the led blink p/y and ensure it does not lit any other color while audio plays"
./test/led+voice.sh $thing_id $2 >>$test_log
testcase "confirm the led only lit purple/yellow (y)" TC14
fi
}
TC15(){
echo "Erase wifi credentials (TP-LINK_66150A is: 6350 5931)"
if [ $1 == "run" ]; then
python ../../aws/w2.py $thing_id/control syst:clrw >>$test_log
testcase "check the logs from Izi: should show something" TC15
fi
}
TC16(){
echo "Test alarm / led override"
if [ $1 == "run" ]; then
echo "the led should go purple, then red (alarm), then gold"
cd ../../izi-server/color
./set_led.sh $thing_id FF00FF >>$test_log
sleep 1
./set_alarm.sh $thing_id on   >>$test_log
sleep 1
echo "color should not change here"
./set_led.sh $thing_id DAA520 >>$test_log
sleep 3
echo "color should change now"
./set_alarm.sh $thing_id off  >>$test_log
cd ../../dev/izi8266
testcase "result" TC16
fi
}
TC17(){
echo "Download file to FS"
if [ $1 == "run" ]; then
./test/download.sh $thing_id dwlf >>$test_log
testcase "check the logs from Izi: should show a file being downloadded" TC17
fi
}
TC18(){
echo "FOTA: update to most recent build"
if [ $1 == "run" ]; then
./test/fw.sh $thing_id # >>$test_log
testcase "check the logs from IZI" TC18
fi
}
TC19(){
echo "FOTA: swap slot (back one version)"
if [ $1 == "run" ]; then
../../aws/w2.py $thing_id/control fota:slot
testcase "check the logs from IZI" TC19
fi
}
TC20(){
echo "set interval to 1 min"
if [ $1 == "run" ]; then
../../aws/w2.py $thing_id/control waldo:interval01Z
testcase "check the logs from IZI" TC20
fi
}
TC21(){
echo "delete file hllo.wav"
if [ $1 == "run" ]; then
../../aws/w2.py $thing_id/control file:delfhllo.wav
../../aws/w2.py $thing_id/control rept:fs
testcase "check the logs from IZI" TC21
fi
}


###############################
timestamp(){
echo >>$test_report
date >>$test_report
git log |head -1 >>$test_report
echo >>$test_log
date >>$test_log
}
###############################
if [ $# -eq 0 ]; then
  echo "Usage: test_all.sh <command>"
  echo "Commands:"
  echo "    list, run, #, edit"
  echo "command : #1 [#2]"
  echo "    #1 is TC number to run"
  echo "    #2 is number of iterations (may not always be used). optional"
  echo "command: run"
  echo "    run all $NUM_TC test cases"
  echo "command: edit"
  echo "    open test report for edition"
  echo "command: cumul"
  echo "    cumulative test results"
  echo "command: oldest"
  echo "    show the 3 oldest test results"
  echo "command: thing <thing_id>"
  echo "    change thing_id (current: $thing_id)"
  echo
else
  case "$1" in
    "list")
      echo "list all test cases"
      for (( i=1 ; i<=$NUM_TC ; i++ )); do
        echo -n "  TC$i: "
        TC$i list
      done
  ;;
  [1-9]*)
    timestamp
    echo "Run TC$1 on $thing_id"
    if [ "$2" == "" ]; then
        iter=3
    else
        iter=$2
    fi
    TC$1 run $iter
  ;;
  "run")
    timestamp
    for (( i=1 ; i<=$NUM_TC ; i++ )); do
      TC$i run 5
    done
    ###############################
    echo "Test Report:"
    cat $test_report
    echo -n "Edit Test Report ?"
    read -N 1 yn; echo
    if [ "$yn" == "y" ]; then
      vi $test_report
    fi
  ;;
  "edit")   vi $test_report ;;
  "thing")  echo $2 >"test/thing_id"; echo -n "now using ";cat test/thing_id ;;
  "cumul")  test/cumul_results.sh $NUM_TC  ;;
  "oldest") test/oldest_tests.sh  $NUM_TC  ;;
  *) echo "invalid command. exiting";;
  esac
fi
