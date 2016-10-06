
sudo cp firmware/izi8266.bin /var/www/html/$1/izi.bin

echo "download and copy FW to flash and run it"
../../aws/w2.py $1/control test:fotaizi.bin
read -p "wait for completion"
sudo rm /var/www/html/$1/izi.bin
 
