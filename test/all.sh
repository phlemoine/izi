#!/bin/bash
test_log=/dev/null
test_report=test/test_report.txt

testcase() {
  res=""
  while [ "$res" == "" ]
  do 
    echo -n "$1 : [y/n] " 
    read -N 1 yn; echo
    case $yn in
      [yY]) res="PASSED";;
      [nN]) res="FAILED";;
    esac 
  done
  echo $2 $res >>$test_report
}

###############################
TC1(){
python ../../aws/w2.py esp8266/control tada.wav >>$test_log
testcase "did you hear tada ?" TC1
}
TC2(){
echo "check the led cycling thru 3 colors and switching off"
./test/cecilia.sh 3 >>$test_log
testcase "did you see the led cycling and turning off?" TC2
}
TC3(){
echo "listen..."
./test/download.sh >>$test_log
testcase "did you hear the message ?" TC3
}
TC4(){
echo "check IZI log:downloading files for playback"
./test/load-fs2.sh >>$test_log
testcase "did all the file downloaded and played properly ?" TC4
}
TC5(){
echo "Downloading a 200kB file"
cp test/socket.files/200k.txt /var/www/html/sampledir/test.txt
python ../../aws/w2.py esp8266/control test:file >$test_log
testcase "check the log and confirm file downloaded succesfully [search for this log: tskdownload: File test.txt download: success (rc=200597)]" TC5
}

###############################
echo >>$test_report
date >>$test_report
git log |head -1 >>$test_report
echo >>$test_log
date >>$test_log
###############################
if [ $# -eq 1 ]; then
  TC$1
else
  for (( i=1 ; i<=5 ; i++ ))
  do
    TC$i
  done
fi
###############################
echo "Test Report:"
cat $test_report
echo -n "Edit Test Report ?"
read -N 1 yn; echo
if [ "$yn" == "y" ]; then
  vi $test_report
fi

