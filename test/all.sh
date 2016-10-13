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
  echo $2 $res $why >>$test_report
}

###############################
TC1(){
echo "Say Hello !"
if [ $# -eq 0 ]; then
python ../../aws/w2.py $thing_id/control hllo.wav >>$test_log
testcase "did you hear hllo ? use inconclusive for bad quality audio" TC1
fi
}
TC2(){
echo "check the led cycling thru 3 colors and switching off"
if [ $# -eq 0 ]; then
./test/cecilia.sh $thing_id 3 >>$test_log
testcase "did you see the led cycling and turning off?" TC2
fi
}
TC3(){
echo "listen..."
if [ $# -eq 0 ]; then
./test/download.sh $thing_id play >>$test_log
testcase "did you hear the message ?" TC3
fi
}
TC4(){
echo "check IZI log:downloading files for playback"
if [ $# -eq 0 ]; then
./test/load-fs.sh $thing_id >>$test_log
testcase "did all the file downloaded and played properly ?" TC4
fi
}
TC5(){
echo "Downloading a 200kB file"
if [ $# -eq 0 ]; then
cp test/socket.files/200k.txt /var/www/html/sampledir/test.txt
python ../../aws/w2.py $thing_id/control test:file >$test_log
testcase "check the log and confirm file downloaded succesfully [search for this log: tskdownload: File test.txt download: success (rc=200597)]" TC5
fi
}
TC6(){
echo "Adding a friend: DELL tablet. No impact on DB"
if [ $# -eq 0 ]; then
#add dell tablet in the list of friends
python ../../aws/w2.py $thing_id/control test:calladdfriend989096fd4ed6K99Z >>$test_log
testcase "check the logs from the server: should show a 'found K'" TC6
fi
}
TC7(){
echo "Changing friend's rssi level so I and r ping pong. No impact on DB"
if [ $# -eq 0 ]; then
#add dell tablet in the list of friends
python ../../aws/w2.py $thing_id/control test:callsetrssir99Z >>$test_log
python ../../aws/w2.py $thing_id/control test:callsetrssiI99Z >>$test_log
testcase "check the logs from waldo: should show a command... and light should go blue and light blue" TC7
fi
}
TC8(){
echo "Init waldo with 5 friends"
if [ $# -eq 0 ]; then
python ../../aws/w2.py $thing_id/status hello >>$test_log
testcase "check the logs from waldo: should show a series of command" TC8
fi
}
TC9(){
echo "Reset Waldo"
if [ $# -eq 0 ]; then
python ../../aws/w2.py $thing_id/control test:rstw >>$test_log
testcase "check the logs from waldo: should show a reset" TC9
fi
}
TC10(){
echo "Reset Izi"
if [ $# -eq 0 ]; then
python ../../aws/w2.py $thing_id/control test:rsti >>$test_log
testcase "check the logs from Izi: should show a reset" TC10
fi
}
TC11(){
echo "Format file system"
if [ $# -eq 0 ]; then
python ../../aws/w2.py $thing_id/control test:form >>$test_log
testcase "check the logs from Izi: should show something" TC11
fi
}
TC12(){
echo "check the led cycling thru rainbow colors and switching off"
if [ $# -eq 0 ]; then
./test/rainbow.sh $thing_id 3 >>$test_log
testcase "did you see the led cycling thru rainbow colors and turning off?" TC12
fi
}
TC13(){
echo "force izi to report status"
if [ $# -eq 0 ]; then
mysql -u root izi -e "select thing_id,version,file_system_used,last_seen,now() from izi_device where thing_id='$thing_id';"
python ../../aws/w2.py $thing_id/control test:rept >>$test_log
read -p "press enter to run sql query" enter
mysql -u root izi -e "select thing_id,version,file_system_used,last_seen,now() from izi_device where thing_id='$thing_id';"
testcase "check database to see updated timestamp and FS usage" TC13
fi
}
TC14(){
echo "led color should not randomly change after audio playback"
if [ $# -eq 0 ]; then
echo "carefully watch the led blink p/y and ensure it does not lit any other color while audio plays"
./test/led+voice.sh $thing_id 5 >>$test_log
testcase "confirm the led only lit purple/yellow (y)" TC14
fi
}
TC15(){
echo "Erase wifi credentials (TP-LINK_66150A is: 6350 5931)"
if [ $# -eq 0 ]; then
python ../../aws/w2.py $thing_id/control test:clrw >>$test_log
testcase "check the logs from Izi: should show something" TC15
fi
}
TC16(){
echo "Test alarm / led override"
if [ $# -eq 0 ]; then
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
if [ $# -eq 0 ]; then
./test/download.sh $thing_id dwlf >>$test_log
testcase "check the logs from Izi: should show a file being downloadded" TC17
fi
}
TC18(){
echo "FOTA: update to most recent build"
if [ $# -eq 0 ]; then
./test/fw.sh $thing_id # >>$test_log
testcase "check the logs from IZI" TC18
fi
}
TC19(){
echo "FOTA: swap slot (back one version)"
if [ $# -eq 0 ]; then
../../aws/w2.py $thing_id/control test:slot
testcase "check the logs from IZI" TC19
fi
}
TC20(){
echo "set interval to 1 min"
if [ $# -eq 0 ]; then
../../aws/w2.py $thing_id/control test:callinterval01Z
testcase "check the logs from IZI" TC20
fi
}
TC21(){
echo "delete file hllo.wav"
if [ $# -eq 0 ]; then
../../aws/w2.py $thing_id/control test:delfhllo.wav
../../aws/w2.py $thing_id/control test:rept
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
  echo "command : #"
  echo "    # is TC number to run"
  echo "command: run"
  echo "    run all $NUM_TC test cases"
  echo "command: edit"
  echo "    open test report for edition"
  echo "command: cumul"
  echo "    cumulative test results"
  echo "command: oldest"
  echo "    show the 3 oldest test results"
  echo "command: thing <thing_id>"
  echo "    change thing_id"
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
    echo "Run TC$i"
    TC$1
  ;;
  "run")
    timestamp
    for (( i=1 ; i<=$NUM_TC ; i++ )); do
      TC$i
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
  "thing")  echo $2 >"test/thing_id" ;;
  "cumul")  test/cumul_results.sh $NUM_TC  ;;
  "oldest") test/oldest_tests.sh  $NUM_TC  ;;
  *) echo "invalid command. exiting";;
  esac
fi
