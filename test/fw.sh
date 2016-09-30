
#echo "format fs"
#../../aws/w2.py esp8266/control test:form
#read -p "wait for completion"

#echo "download files"
cp firmware/izi8266.bin /var/www/html/sampledir/izi.bin
#cp /var/www/html/sampledir/izi$1 /var/www/html/sampledir/izi.bin
#../../aws/w2.py esp8266/control test:dwlfizi.bin
#../../aws/w2.py esp8266/control test:dwlfhllo.wav
#read -p "wait for completion"

echo "download amd copy FW to flash and run it"
../../aws/w2.py esp8266/control test:fotaizi.bin
read -p "wait for completion"
rm /var/www/html/sampledir/izi.bin
 
