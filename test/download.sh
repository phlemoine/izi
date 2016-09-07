rnd=`shuf -i 1000-9999 -n 1`
echo $rnd
cp test/download-test.wav /var/www/html/sampledir/$rnd.wav
python ../../aws/w2.py esp8266/control $rnd.wav

