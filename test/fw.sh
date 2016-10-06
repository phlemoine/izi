
#echo "format fs"
#../../aws/w2.py thing42/control test:form
#read -p "wait for completion"

#echo "download files"
sudo cp firmware/izi8266.bin /var/www/html/thing41/izi.bin
#cp /var/www/html/sampledir/izi$1 /var/www/html/sampledir/izi.bin
#../../aws/w2.py thing42/control test:dwlfizi.bin
#../../aws/w2.py thing42/control test:dwlfhllo.wav
#read -p "wait for completion"

echo "download and copy FW to flash and run it"
../../aws/w2.py thing41/control test:fotaizi.bin
read -p "wait for completion"
sudo rm /var/www/html/thing41/izi.bin
 
