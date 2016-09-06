python ../../aws/w2.py esp8266/control test:colo
cp ../festival/festival.out /var/www/html/sampledir/hlo7.wav
python ../../aws/w2.py esp8266/control hlo7.wav
sleep 10
python ../../aws/w2.py esp8266/control test:file
sleep 10
python ../../aws/w2.py esp8266/control hlo7.wav

python ../../aws/w2.py esp8266/control test:colg
